# RFC-0001: Block-Scaled FP8 & FP4 Microscaling (`occ.ext.fp8_fp4`)

- **Status:** Experimental (`EXP`)
- **Extension Name:** `occ.ext.fp8_fp4`
- **Struct Type:** `OCC_EXT_TYPE_FP8_SCALING` (`0x00010003u`)
- **Author:** Extensions WG

## 1. Motivation

Modern AI training and inference accelerators increasingly execute matrix multiplications using **FP8 (E4M3 / E5M2)** and **FP4 (E2M1)** block-scaled microscaling formats (MX-style power-of-two shared exponents). Baking these formats directly into the core OCC 1.0 ABI would exclude CPUs, older GPUs, and edge DSPs that lack native FP4/FP8 units.

## 2. Proposal

Expose FP8/FP4 scaling as an optional `p_next` descriptor chained onto `occ_launch_config_t`:

```c
typedef struct occ_ext_fp8_scaling_t {
    occ_ext_header_t header; /* struct_type = OCC_EXT_TYPE_FP8_SCALING */
    uint32_t element_format; /* 0 = FP8_E4M3, 1 = FP8_E5M2, 2 = FP4_E2M1 */
    uint32_t block_size;     /* e.g., 16 or 32 elements sharing one scale */
    float    global_scale;   /* Optional tensor-wide scaling factor */
} occ_ext_fp8_scaling_t;
```

## 3. Discovery & Fallback

- Query support via `occ_query_extension(device_idx, "occ.ext.fp8_fp4", &ver)`.
- When `header.required == 1` and the provider does not support `occ.ext.fp8_fp4`, the call MUST fail with `OCC_ERROR_UNSUPPORTED`.
- When `header.required == 0`, providers may execute in FP32/FP16 fallback mode using software dequantization.

## 4. Graduation Criteria (`EXP` -> `EXT`)

1. Two independent conforming providers (including `ref_cpu` software reference).
2. Deterministic rounding & overflow conformance tests in `tests/conformance/extensions/`.
3. Approved 2/3 TSC vote.
