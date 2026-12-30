"""Zero-rewrite Python/DLPack adapters that run arrays directly through OCC."""

from __future__ import annotations

import time
from dataclasses import dataclass
from typing import Any, List, Optional, Sequence

from .runtime import LaunchConfig, PayloadDesc, Runtime

try:
    import numpy as np  # type: ignore
except ImportError:  # pragma: no cover
    np = None  # type: ignore

VEC_ADD_IR = """\
OCC_IR_V1
KERNEL vec_add(a, b, out, n)
  LET gid = GLOBAL_ID_X
  IF_GE gid n RET
  LOAD r0 a gid
  LOAD r1 b gid
  ADD r2 r0 r1
  STORE out gid r2
END
"""

SAXPY_IR = """\
OCC_IR_V1
KERNEL saxpy(x, y, alpha, n)
  LET gid = GLOBAL_ID_X
  IF_GE gid n RET
  LOAD r0 x gid
  LOAD r1 y gid
  SCALE r2 r0 alpha
  ADD r3 r2 r1
  STORE y gid r3
END
"""

FMA_IR = """\
OCC_IR_V1
KERNEL fma(a, b, c, out, n)
  LET gid = GLOBAL_ID_X
  IF_GE gid n RET
  LOAD r0 a gid
  LOAD r1 b gid
  LOAD r2 c gid
  FMA r3 r0 r1 r2
  STORE out gid r3
END
"""


@dataclass
class BackendRunResult:
    device_index: int
    provider_id: str
    implementation_tag: str
    selected_payload_index: int
    elapsed_ms: float
    max_abs_diff: float
    output: Any


def _to_float32_array(obj: Any) -> Any:
    if np is not None:
        if hasattr(obj, "__dlpack__") and not isinstance(obj, np.ndarray):
            return np.asarray(np.from_dlpack(obj), dtype=np.float32).reshape(-1)
        return np.ascontiguousarray(obj, dtype=np.float32).reshape(-1)
    return [float(x) for x in obj]


def _pack_f32(arr: Any) -> tuple[bytes, int]:
    if np is not None and isinstance(arr, np.ndarray):
        return arr.tobytes(), int(arr.size)
    import struct
    return struct.pack(f"<{len(arr)}f", *arr), len(arr)


def _materialize_output(buf: Any, stream: Any, n: int) -> Any:
    """Copy out of device buffer BEFORE context exit frees device memory."""
    if np is not None:
        # Use zero-copy DLPack export and .copy() so returned ndarray owns its memory safely.
        return np.from_dlpack(buf).copy()
    import struct
    raw = buf.copy_to_bytes(stream)
    return list(struct.unpack(f"<{n}f", raw))


def _max_abs_diff(a: Any, b: Any) -> float:
    if np is not None:
        return float(np.max(np.abs(np.asarray(a, dtype=np.float32) - np.asarray(b, dtype=np.float32))))
    return max((abs(float(x) - float(y)) for x, y in zip(a, b)), default=0.0)


def _run_op_on_device(
    rt: Runtime,
    device_index: int,
    op_name: str,
    arrays: Sequence[Any],
    alpha: float = 1.0,
    block_size: int = 128,
) -> tuple[Any, int, float]:
    if op_name == "vec_add":
        if len(arrays) != 2:
            raise ValueError("vec_add expects exactly 2 input arrays (a, b)")
        ir_text, kernel_name = VEC_ADD_IR, "vec_add"
    elif op_name == "saxpy":
        if len(arrays) != 2:
            raise ValueError("saxpy expects exactly 2 input arrays (x, y)")
        ir_text, kernel_name = SAXPY_IR, "saxpy"
    elif op_name == "fma":
        if len(arrays) != 3:
            raise ValueError("fma expects exactly 3 input arrays (a, b, c)")
        ir_text, kernel_name = FMA_IR, "fma"
    else:
        raise ValueError(f"Unsupported op_name: {op_name!r}")

    packed = [_pack_f32(_to_float32_array(a)) for a in arrays]
    n = packed[0][1]
    if any(sz != n for _b, sz in packed):
        raise ValueError("All input arrays must have the same length.")
    grid = (n + block_size - 1) // block_size
    cfg = LaunchConfig(grid=(grid, 1, 1), block=(block_size, 1, 1))
    bundle = [PayloadDesc("occ.ir.v1", ir_text.encode("utf-8"))]

    with rt.create_device(device_index) as dev, dev.create_stream() as stream:
        with dev.load_bundle(bundle) as mod, mod.kernel(kernel_name) as kernel:
            selected_idx = mod.selected_index
            bufs = [dev.alloc((n,), itemsize=4) for _ in packed]
            try:
                t0 = time.perf_counter()
                for b, (raw, _sz) in zip(bufs, packed):
                    b.copy_from_bytes(stream, raw)

                if op_name == "vec_add":
                    d_out = dev.alloc((n,), itemsize=4)
                    try:
                        kernel.launch(stream, cfg, [bufs[0], bufs[1], d_out, n])
                        stream.sync()
                        elapsed_ms = (time.perf_counter() - t0) * 1000.0
                        result = _materialize_output(d_out, stream, n)
                    finally:
                        d_out.close()
                elif op_name == "saxpy":
                    kernel.launch(stream, cfg, [bufs[0], bufs[1], float(alpha), n])
                    stream.sync()
                    elapsed_ms = (time.perf_counter() - t0) * 1000.0
                    result = _materialize_output(bufs[1], stream, n)
                else:  # fma
                    d_out = dev.alloc((n,), itemsize=4)
                    try:
                        kernel.launch(stream, cfg, [bufs[0], bufs[1], bufs[2], d_out, n])
                        stream.sync()
                        elapsed_ms = (time.perf_counter() - t0) * 1000.0
                        result = _materialize_output(d_out, stream, n)
                    finally:
                        d_out.close()
            finally:
                for b in bufs:
                    b.close()

    return result, selected_idx, elapsed_ms


def vec_add(a: Any, b: Any, device_index: int = 0) -> Any:
    """Zero-rewrite vector addition across any OCC-conformant device."""
    with Runtime() as rt:
        out, _idx, _ms = _run_op_on_device(rt, device_index, "vec_add", [a, b])
        return out


def saxpy(alpha: float, x: Any, y: Any, device_index: int = 0) -> Any:
    """Zero-rewrite SAXPY (y = alpha * x + y) across any OCC-conformant device."""
    with Runtime() as rt:
        out, _idx, _ms = _run_op_on_device(rt, device_index, "saxpy", [x, y], alpha=alpha)
        return out


def fma(a: Any, b: Any, c: Any, device_index: int = 0) -> Any:
    """Zero-rewrite fused multiply-add (a * b + c) across any OCC-conformant device."""
    with Runtime() as rt:
        out, _idx, _ms = _run_op_on_device(rt, device_index, "fma", [a, b, c])
        return out


def run_across_all_backends(
    op_name: str,
    *arrays: Any,
    alpha: float = 1.0,
    block_size: int = 128,
) -> List[BackendRunResult]:
    """Execute one kernel op identically across every manifest-discovered OCC provider."""
    results: List[BackendRunResult] = []
    with Runtime() as rt:
        ref_output: Optional[Any] = None
        for idx in range(rt.device_count):
            info = rt.device_info(idx)
            out, chosen, elapsed_ms = _run_op_on_device(
                rt, idx, op_name, arrays, alpha=alpha, block_size=block_size
            )
            if ref_output is None:
                ref_output = out
            diff = _max_abs_diff(out, ref_output)
            results.append(
                BackendRunResult(
                    device_index=idx,
                    provider_id=info.provider_id,
                    implementation_tag=info.implementation_tag,
                    selected_payload_index=chosen,
                    elapsed_ms=elapsed_ms,
                    max_abs_diff=diff,
                    output=out,
                )
            )
    return results
