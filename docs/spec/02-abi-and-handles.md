# Spec 02 — C ABI, Versioning & Handles

## 1. ABI Stability Guarantee

The core ABI defined in `include/occ/occ.h` follows strict semantic stability:
- `OCC_API_VERSION_1_0` is encoded as `0x00010000u` (`(major << 16) | (minor << 8) | patch`).
- Function signatures, enum discriminants, and struct field layouts for `occ_ext_header_t`, `occ_payload_desc_t`, and `occ_launch_config_t` are **frozen** within major version `1`.
- Optional future features are introduced strictly via `p_next` extension structs, `occ_get_proc_address()`, or `occ_acquire_table()`.

## 2. Opaque Handles

All runtime objects are opaque pointer typedefs:
- `occ_instance_handle` — Runtime instance scope (reserved for multi-instance hosts)
- `occ_device_handle` — Logical device bound to one discovered provider
- `occ_stream_handle` — Asynchronous command queue on a device
- `occ_module_handle` — Loaded executable payload container
- `occ_kernel_handle` — Named entry-point kernel resolved from a module

Callers MUST treat handle values as opaque tokens and destroy them using the paired destructor (`occ_*_destroy`). Passing `NULL` to any `*_destroy` function is a safe no-op.

## 3. Extension Chaining (`occ_ext_header_t`)

```c
typedef struct occ_ext_header_t {
    uint32_t struct_type;
    uint32_t required;
    const struct occ_ext_header_t* p_next;
} occ_ext_header_t;
```

Validation rules enforced by `occ_validate_ext_chain()`:
1. Walk `cur = p_next` while `cur != NULL`.
2. Reject chains exceeding depth `64` (cycle guard) with `OCC_ERROR_INVALID_ARG`.
3. If `cur->struct_type` is recognized by the loader/provider, validate and consume it.
4. If `cur->struct_type` is **unknown** and `cur->required != 0`, return `OCC_ERROR_UNSUPPORTED`.
5. If `cur->struct_type` is **unknown** and `cur->required == 0`, skip cleanly and advance to `cur->p_next`.

## 4. Error Contract (`occ_status_t`)

| Value | Code | Meaning |
| --- | --- | --- |
| `OCC_SUCCESS` | `0` | Operation succeeded |
| `OCC_ERROR_INVALID_ARG` | `1` | Null required pointer, invalid index, or malformed chain/IR |
| `OCC_ERROR_OUT_OF_MEMORY` | `2` | Device or host allocation failure |
| `OCC_ERROR_DEVICE_LOST` | `3` | Hardware reset, disconnect, or unrecoverable device fault |
| `OCC_ERROR_UNSUPPORTED` | `4` | Missing required extension, table, or feature |
| `OCC_ERROR_INCOMPATIBLE_PAYLOAD` | `5` | No payload in descriptor/bundle is executable by this provider |

Use `occ_status_string(status)` to format human-readable diagnostics.

## 5. Thread Safety

- `occ_init` / `occ_shutdown` MUST be externally synchronized against concurrent lifecycle calls.
- Concurrent calls to `occ_device_create`, `occ_malloc`, `occ_free`, and `occ_module_load_payload` on distinct handles are safe.
- Submitting commands to the same `occ_stream_handle` from multiple threads simultaneously requires external synchronization unless a provider advertises concurrent submission.
