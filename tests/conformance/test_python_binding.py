"""Python bindings, DLPack zero-copy, and provider manifest schema tests."""

from __future__ import annotations

import json
import os
from pathlib import Path

import jsonschema
import numpy as np
import pytest

from opencompute import (
    LaunchConfig,
    PayloadDesc,
    Runtime,
    fma,
    from_dlpack,
    run_across_all_backends,
    saxpy,
    vec_add,
)

REPO_ROOT = Path(__file__).resolve().parents[2]
SCHEMA_PATH = REPO_ROOT / "schemas" / "provider-manifest.schema.json"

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


def test_generated_manifests_match_schema() -> None:
    schema = json.loads(SCHEMA_PATH.read_text(encoding="utf-8"))
    manifest_dir = os.environ.get("OCC_MANIFEST_DIRS")
    assert manifest_dir, "OCC_MANIFEST_DIRS must be set to generated manifests directory"
    files = list(Path(manifest_dir).glob("*.json"))
    assert len(files) >= 2
    for mf in files:
        doc = json.loads(mf.read_text(encoding="utf-8"))
        jsonschema.validate(instance=doc, schema=schema)


def test_template_manifest_matches_schema() -> None:
    schema = json.loads(SCHEMA_PATH.read_text(encoding="utf-8"))
    tpl = json.loads(
        (REPO_ROOT / "src" / "plugins" / "plugin_template" / "manifest.template.json").read_text(
            encoding="utf-8"
        )
    )
    jsonschema.validate(instance=tpl, schema=schema)


def test_manifest_schema_rejects_invalid_doc() -> None:
    schema = json.loads(SCHEMA_PATH.read_text(encoding="utf-8"))
    bad = {"schema_version": "1.0.0", "provider_id": "BAD ID"}
    with pytest.raises(jsonschema.ValidationError):
        jsonschema.validate(instance=bad, schema=schema)


def test_python_vec_add_and_dlpack_roundtrip() -> None:
    n = 256
    a = np.linspace(0.0, 12.0, n, dtype=np.float32)
    b = np.linspace(5.0, -3.0, n, dtype=np.float32)

    with Runtime() as rt:
        assert rt.device_count >= 2
        with rt.create_device(0) as dev, dev.create_stream() as stream:
            with (
                dev.alloc((n,), itemsize=4) as d_a,
                dev.alloc((n,), itemsize=4) as d_b,
                dev.alloc((n,), itemsize=4) as d_out,
                dev.load_module("occ.ir.v1", VEC_ADD_IR) as mod,
                mod.kernel("vec_add") as kernel,
            ):
                d_a.copy_from_bytes(stream, a)
                d_b.copy_from_bytes(stream, b)
                kernel.launch(
                    stream,
                    LaunchConfig(grid=(4, 1, 1), block=(64, 1, 1)),
                    [d_a, d_b, d_out, n],
                )
                stream.sync()

                # Zero-copy view via NumPy's DLPack consumer
                out_np = np.from_dlpack(d_out)
                assert out_np.shape == (n,)
                assert out_np.dtype == np.float32
                np.testing.assert_allclose(out_np, a + b, rtol=1e-5, atol=1e-5)

                # Zero-copy view via OCC's own from_dlpack consumer
                meta = from_dlpack(d_out)
                assert meta["shape"] == (n,)
                assert meta["bits"] == 32
                meta["release"]()


def test_python_bundle_fallback_and_extensions() -> None:
    with Runtime() as rt:
        providers = [rt.device_info(i).provider_id for i in range(rt.device_count)]
        assert "occ.ref_cpu" in providers
        assert "occ.portable_ir" in providers
        ref_idx = providers.index("occ.ref_cpu")
        assert rt.query_extension(ref_idx, "occ.ext.fp8_fp4") >= 1
        assert rt.query_extension(ref_idx, "occ.ext.nonexistent") == 0

        with rt.create_device(ref_idx) as dev:
            bundle = [
                PayloadDesc("x.unknown.isa", b"\x00\x01\x02\x03"),
                PayloadDesc("occ.ir.v1", VEC_ADD_IR.encode("utf-8")),
            ]
            with dev.load_bundle(bundle) as mod:
                assert mod.selected_index == 1


def test_python_zero_rewrite_adapters_and_multi_backend() -> None:
    n = 128
    a = np.linspace(0.0, 8.0, n, dtype=np.float32)
    b = np.linspace(2.0, -1.0, n, dtype=np.float32)
    c = np.linspace(-3.0, 4.0, n, dtype=np.float32)

    np.testing.assert_allclose(vec_add(a, b), a + b, rtol=1e-5, atol=1e-5)
    np.testing.assert_allclose(saxpy(2.5, a, b), 2.5 * a + b, rtol=1e-5, atol=1e-5)
    np.testing.assert_allclose(fma(a, b, c), a * b + c, rtol=1e-5, atol=1e-5)

    results = run_across_all_backends("fma", a, b, c)
    assert len(results) >= 2
    pids = {r.provider_id for r in results}
    assert "occ.ref_cpu" in pids
    assert "occ.portable_ir" in pids
    for r in results:
        assert r.max_abs_diff <= 1e-5
        np.testing.assert_allclose(r.output, a * b + c, rtol=1e-5, atol=1e-5)

