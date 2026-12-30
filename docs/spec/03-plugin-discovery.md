# Spec 03 — Manifest-Driven Plug-In Discovery

## 1. Zero-Vendor-List Architecture

The OCC loader (`src/loader/plugin_loader.c`) contains **zero hardcoded vendor names, device IDs, or target lists**. Every compute backend—including the spec reference CPU backend (`ref_cpu`) and portable IR backend (`portable_ir`)—is discovered dynamically at `occ_init()` time via declarative JSON manifests conforming to `schemas/provider-manifest.schema.json`.

## 2. Manifest Search Order

When `occ_init()` runs, the loader scans directories in the following order:

1. **`OCC_MANIFEST_DIRS` environment variable** (`;` separated on Windows, `:` separated on POSIX).
2. **`<loader_binary_dir>/manifests/`** (sibling directory next to `occ.dll` / `libocc.so`).
3. **Standard user directory:**
   - Windows: `%LOCALAPPDATA%\opencompute-core\manifests`
   - POSIX: `$XDG_CONFIG_HOME/opencompute-core/manifests` or `~/.config/opencompute-core/manifests`
4. **Standard system directory:**
   - Windows: `%ProgramData%\opencompute-core\manifests`
   - POSIX: `/etc/opencompute-core/manifests`

Every `*.json` file in those directories is parsed. Invalid manifests are skipped with diagnostic warnings without crashing discovery of healthy providers.

## 3. Deduplication, Priority & Binding

1. **Deduplication:** If multiple manifests share the same `provider_id`, the first discovered entry (or higher priority entry within the same directory scan) wins.
2. **Priority Sorting:** Discovered providers are sorted by descending `priority` (higher integer = lower global device indices).
3. **Dynamic Loading:** For each manifest:
   - Relative `library_path` values are resolved against the manifest file's directory.
   - The loader opens the shared library (`LoadLibraryA` / `dlopen`) and looks up the single exported entry point:
     ```c
     occ_status_t occ_plugin_bind(uint32_t host_abi_version,
                                  const occ_ext_header_t* p_next,
                                  const occ_plugin_vtable_t** out_vtable);
     ```
   - The loader verifies `vtable != NULL` and `vtable->abi_version == OCC_PLUGIN_ABI_VERSION` and validates required function pointers.
4. **Device Table Construction:** Each bound provider's devices are appended sequentially to the flat global device table (`0..device_count - 1`). Calls on any `occ_device_handle`, `occ_stream_handle`, `occ_module_handle`, or `occ_kernel_handle` dispatch through that handle's captured `vtable` pointer—enabling true heterogeneous multi-provider execution within one process.

## 4. Library Function Tables (`acquire_table`)

Instead of bloating `occ.h` with domain-specific APIs, providers expose versioned structs of function pointers via `occ_acquire_table()`:

```c
occ_math_linalg_v1_t* linalg = NULL;
occ_status_t st = occ_acquire_table(dev, "math.linalg.v1", 1, NULL, (void**)&linalg);
```

This keeps the core loader minimal while letting hardware providers ship hand-tuned GEMM, FFT, collective, and custom compiler pass tables.
