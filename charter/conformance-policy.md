# OCC Conformance & Certification Policy

## 1. Purpose

The **OCC Conformance Program** guarantees that applications compiled against `include/occ/occ.h` behave predictably across diverse CPUs, GPUs, NPUs, FPGAs, and accelerators without vendor lock-in.

## 2. Conformance Profiles

### Mandatory Core Profile (`OCC-Core-1.0`)
Every provider claiming **"OCC-Conformant"** MUST pass **100%** of tests in:
- `tests/conformance/core/` (lifecycle, memory ordering litmus tests, stream synchronization, ABI & `p_next` validation, invalid argument error contracts).
- `tests/conformance/portability/` (multi-payload fallback selection and deterministic `OCC_ERROR_INCOMPATIBLE_PAYLOAD` rejection).
- JSON manifest validation against `schemas/provider-manifest.schema.json`.
- Zero reliance on hardcoded vendor identifiers in the OCC loader.

### Optional Extension Profiles (`OCC-Ext-*`)
Providers advertise optional extensions in their manifest and via `occ_query_extension()`. For every extension advertised, the provider MUST pass the corresponding suite in `tests/conformance/extensions/`:
- `math.linalg.v1` — Numerical accuracy within specified FP32 tolerance (`<= 1e-4` relative error for GEMM/AXPY/DOT).
- `comm.collective.v1` — Collective reduction determinism and buffer integrity.
- `occ.ext.fp8_fp4` — RFC-0001 microscaling descriptor acceptance and numeric reference bounds.
- `occ.ext.async_dma` — RFC-0002 asynchronous tile DMA ordering invariants.

## 3. Reproducible Verification Workflow

A certification submission consists of:
1. The provider manifest JSON conforming to `schemas/provider-manifest.schema.json`.
2. Build provenance (provider version, OS/arch, ABI version).
3. Unmodified CTest output (`ctest --test-dir build -C Release --output-on-failure`) executed with `OCC_MANIFEST_DIRS` pointing solely to the candidate provider manifest directory.
4. Schema validation output from `pytest tests/conformance/test_python_binding.py`.

## 4. Trademark Usage

Only implementations that have passed the Mandatory Core Profile for a published spec revision may display the **"OCC-Conformant 1.0"** mark. Partial or experimental implementations MUST label themselves **"OCC-Experimental"**.
