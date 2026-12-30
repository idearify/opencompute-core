"""Example: Zero-copy DLPack vector addition with OpenCompute Core and NumPy."""

import numpy as np
from opencompute import LaunchConfig, Runtime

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


def main() -> None:
    n = 1024
    a_host = np.linspace(0.0, 10.0, n, dtype=np.float32)
    b_host = np.linspace(1.0, 5.0, n, dtype=np.float32)

    with Runtime() as rt:
        info = rt.device_info(0)
        print(f"Using provider: {info.provider_id} ({info.implementation_tag})")

        with rt.create_device(0) as dev, dev.create_stream() as stream:
            with (
                dev.alloc((n,), itemsize=4) as d_a,
                dev.alloc((n,), itemsize=4) as d_b,
                dev.alloc((n,), itemsize=4) as d_out,
                dev.load_module("occ.ir.v1", VEC_ADD_IR) as mod,
                mod.kernel("vec_add") as kernel,
            ):
                d_a.copy_from_bytes(stream, a_host)
                d_b.copy_from_bytes(stream, b_host)

                block = 128
                grid = (n + block - 1) // block
                kernel.launch(
                    stream,
                    LaunchConfig(grid=(grid, 1, 1), block=(block, 1, 1)),
                    [d_a, d_b, d_out, n],
                )
                stream.sync()

                # Zero-copy DLPack view into NumPy!
                out_np = np.from_dlpack(d_out)
                expected = a_host + b_host
                assert np.allclose(out_np, expected), "Mismatch!"
                print(f"DLPack vec_add OK (max diff = {np.max(np.abs(out_np - expected)):.3e})")


if __name__ == "__main__":
    main()
