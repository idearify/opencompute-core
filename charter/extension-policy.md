# OCC Extension Policy & Registry Rules

This policy defines how capabilities evolve outside the frozen core ABI (`include/occ/occ.h`) so hardware innovation proceeds rapidly without fragmenting portability or forcing core spec churn.

## 1. Naming Convention

Every extension string reported via `occ_query_extension()` and provider manifests MUST follow lowercase dot-separated namespaces:

```text
occ.<tier>.<domain>[_<subfeature>]
```

- `occ.exp.<name>` — Experimental (vendor-neutral draft or prototype RFC).
- `occ.ext.<name>` — Ratified optional extension profile with conformance tests.
- `occ.core.<name>` — Graduated core capability guaranteed by every conformant provider.
- `x.<reverse-domain>.<name>` — Private/vendor-specific experimental extension (e.g., `x.example.custom_tensor_v1`). MUST NOT be registered inside the `occ.*` namespace without TSC approval.

Library function tables acquired via `occ_acquire_table()` use `<domain>.<library>.v<major>`:
- `math.linalg.v1`
- `comm.collective.v1`
- `signal.fft.v1` (reserved)
- `nn.primitives.v1` (reserved)

## 2. Stability Tiers

| Tier | Namespace | Stability Guarantee | Conformance Requirement |
| --- | --- | --- | --- |
| **EXP** | `occ.exp.*` | Breaking changes allowed across RFC revisions | Prototype test + reference doc |
| **EXT** | `occ.ext.*` | Additive-only; breaking changes require `_v2` suffix | Full extension conformance suite + ≥ 2 independent implementations |
| **CORE** | `occ.core.*` | Frozen ABI/semantics within major version | Mandatory for "OCC-Conformant" core badge |

## 3. `struct_type` Allocation Registry

Extension descriptors chained through `occ_ext_header_t.p_next` are uniquely identified by a 32-bit `struct_type`:

| Range | Purpose |
| --- | --- |
| `0x00000000` | Reserved (invalid) |
| `0x00000001 – 0x0000FFFF` | OCC Core reserved structs |
| `0x00010000 – 0x0001FFFF` | Ratified `EXT` profile structs |
| `0x70000000 – 0x7FFFFFFF` | Private / vendor experimental (`x.*`) |
| `0x80000000 – 0xFFFFFFFF` | Reserved for future major versions |

Current assignments in `include/occ/occ_ext.h`:

| Constant | Value | Status |
| --- | --- | --- |
| `OCC_EXT_TYPE_STREAM_PRIORITY` | `0x00010001u` | `EXT` |
| `OCC_EXT_TYPE_PAYLOAD_HINT` | `0x00010002u` | `EXT` |
| `OCC_EXT_TYPE_FP8_SCALING` | `0x00010003u` | `EXP` (RFC-0001) |
| `OCC_EXT_TYPE_ASYNC_DMA` | `0x00010004u` | `EXP` (RFC-0002) |
| `OCC_EXT_TYPE_COLLECTIVE_CONFIG` | `0x00010005u` | `EXP` (RFC-0003) |

## 4. `required` vs. Advisory Chaining

- When `occ_ext_header_t.required == 0` (advisory): a provider that does not recognize `struct_type` MUST silently skip the struct and continue traversing `p_next`.
- When `occ_ext_header_t.required != 0` (required): a provider that does not recognize `struct_type` MUST reject the call with `OCC_ERROR_UNSUPPORTED`.
- Loaders and providers MUST enforce cycle/depth protection (maximum chain depth: `64`).

## 5. Deprecation & Removal Policy

1. A deprecated `EXT` extension remains supported for at least **2 minor releases** or **12 months** (whichever is longer).
2. Manifests SHOULD continue listing deprecated extensions during the transition window with a deprecation notice in metadata.
3. Removal of a `CORE` feature is forbidden within the same major API version (`OCC_API_VERSION_1_x`).
