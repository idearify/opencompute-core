# Plan — OpenCompute Core (OCC) v2 (Vendor-Neutral, Extensible, Plug-In)

Building an open-source, CUDA-like framework—**OpenCompute Core (OCC)**—works best as a **vendor-neutral, layered standard and runtime** rather than a single monolithic compiler or a set of hardcoded silicon adapters. Instead of baking vendor names or proprietary assumptions into the core, OCC composes existing open standards (**MLIR**, **StableHLO**, **SPIR-V**, **LLVM**, **DLPack**) behind a minimal C ABI, chained extension descriptors, a tagged IR/payload envelope, and **manifest-driven plug-in discovery**.

---

## 1. Repository & Documentation Layout

```text
opencompute-core/
├── charter/
│   ├── governance.md                    # Neutral governance, quorum, royalty-free/reciprocal IP
│   ├── extension-policy.md              # Naming, stability tiers (EXP/EXT/CORE), deprecation
│   └── conformance-policy.md            # Mandatory core vs. optional profile compliance rules
├── docs/
│   ├── spec/
│   │   ├── 01-memory-and-execution.md   # Grids, tiles, subgroups, fences, queues, traps
│   │   ├── 02-abi-and-handles.md        # C ABI stability, versioning, p_next chaining, errors
│   │   ├── 03-plugin-discovery.md       # Manifest-driven ICD/plugin discovery (zero vendor list)
│   │   ├── 04-ir-and-payloads.md        # Canonical IR + tagged opaque/custom payload envelopes
│   │   └── 05-porting-and-lowering.md   # Custom compiler passes, library tables, fallbacks
│   ├── guides/
│   │   ├── porting-kernels.md           # Lowering kernels/graphs + fallback payload bundling
│   │   └── conformance-suite.md         # Required verification tests for "OCC-Conformant"
│   └── rfcs/                            # Numbered extension profiles (FP8/FP4, async DMA, collectives)
├── schemas/
│   └── provider-manifest.schema.json    # Declarative metadata (ABI, extensions, formats, tables)
├── include/occ/
│   ├── occ.h                            # Core C ABI + p_next extension header + proc lookup
│   ├── occ_plugin.h                     # Generic provider/plugin & library-table contract
│   └── occ_ext.h                        # Extension registration & capability helpers
├── src/
│   ├── loader/                          # Manifest scanner, ABI negotiator, zero-vendor dispatch
│   ├── runtime/                         # Streams, events, pools, capture graphs, fallback routing
│   ├── compiler/                        # Pluggable MLIR/StableHLO/tile pass pipeline
│   └── plugins/
│       ├── ref_cpu/                     # Spec-only reference interpreter for conformance
│       ├── portable_ir/                 # Baseline execution backend via open IR/SPIR-V
│       └── plugin_template/             # Generic bring-up skeleton for any new accelerator
├── bindings/
│   ├── cpp/                             # RAII C++17/20 wrapper (occ::Device, occ::Stream, Buffer)
│   ├── python/                          # ctypes/nanobind bindings + DLPack interop
│   ├── rust/                            # occ-sys + safe Rust wrapper
│   └── go/                              # cgo bindings
└── tests/conformance/
    ├── core/                            # Mandatory memory-ordering litmus & lifecycle tests
    ├── extensions/                      # Per-extension compliance suites
    └── portability/                     # Multi-payload fallback & round-trip tests

```

## 2. Core Libraries & Dependencies

| Layer | Role | Recommended Open-Source Dependencies |
| --- | --- | --- |
| **Loader & Runtime** | Manifest-driven plugin discovery, `p_next` validation, queues, allocators | C17/C++20, dynamic library loader, lock-free ring buffers |
| **Graph & Kernel IR** | Portable ML graphs, progressive lowering, composable pass plug-ins | **LLVM / MLIR**, **StableHLO** (or **IREE** compiler/runtime pieces) |
| **Portable Fallback** | Baseline execution on programmable accelerators without custom payloads | **SPIR-V** tools, open compute/graphics headers |
| **Plug-In Backends** | Native execution via external provider manifests (no core hardcoding) | External ICD/plugin `.so`/`.dll` packages (ISA emitters, runtime bridges, custom NPUs) |
| **Tensor Interop** | Zero-copy exchange across runtimes and frameworks | **DLPack** |
| **Build & Packaging** | Reproducible cross-platform builds & conformance CI | CMake + Ninja, Conan/vcpkg or OCI toolchains |

## 3. Normative Interfaces & Reference Loader

### `include/occ/occ.h` (Core ABI with Extension Chaining & Capability Lookup)

```c
#ifndef OCC_H
#define OCC_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OCC_API_VERSION_1_0 0x00010000u

typedef enum occ_status_t {
    OCC_SUCCESS = 0,
    OCC_ERROR_INVALID_ARG = 1,
    OCC_ERROR_OUT_OF_MEMORY = 2,
    OCC_ERROR_DEVICE_LOST = 3,
    OCC_ERROR_UNSUPPORTED = 4,
    OCC_ERROR_INCOMPATIBLE_PAYLOAD = 5
} occ_status_t;

typedef struct occ_ext_header_t {
    uint32_t struct_type;               /* Registered or namespaced extension struct ID */
    uint32_t required;                  /* Non-zero: fail if provider does not recognize */
    const struct occ_ext_header_t* p_next;
} occ_ext_header_t;

typedef struct occ_instance_t* occ_instance_handle;
typedef struct occ_device_t* occ_device_handle;
typedef struct occ_stream_t* occ_stream_handle;
typedef struct occ_module_t* occ_module_handle;
typedef struct occ_kernel_t* occ_kernel_handle;

typedef struct occ_payload_desc_t {
    const char* format_tag;             /* e.g., "occ.ir.v1" or provider-declared tag */
    const void* bytes;
    size_t size;
    const occ_ext_header_t* p_next;
} occ_payload_desc_t;

typedef struct occ_launch_config_t {
    uint32_t grid_x, grid_y, grid_z;
    uint32_t block_x, block_y, block_z;
    uint32_t shared_mem_bytes;
    const occ_ext_header_t* p_next;
} occ_launch_config_t;

occ_status_t occ_init(const occ_ext_header_t* p_next, uint32_t* device_count);
void         occ_shutdown(void);

occ_status_t occ_query_extension(uint32_t device_index, const char* ext_name, uint32_t* out_version);
void*        occ_get_proc_address(const char* symbol_name);

occ_status_t occ_device_create(uint32_t index, occ_device_handle* out_device);
void         occ_device_destroy(occ_device_handle device);

occ_status_t occ_stream_create(occ_device_handle device, occ_stream_handle* out_stream);
occ_status_t occ_stream_synchronize(occ_stream_handle stream);
void         occ_stream_destroy(occ_stream_handle stream);

occ_status_t occ_malloc(occ_device_handle device, size_t bytes, void** out_ptr);
occ_status_t occ_free(occ_device_handle device, void* ptr);
occ_status_t occ_memcpy_h2d_async(occ_stream_handle stream, void* dst, const void* src, size_t bytes);
occ_status_t occ_memcpy_d2h_async(occ_stream_handle stream, void* dst, const void* src, size_t bytes);

occ_status_t occ_module_load_payload(occ_device_handle device, const occ_payload_desc_t* payload,
                                     occ_module_handle* out_module);
occ_status_t occ_kernel_get(occ_module_handle module, const char* name, occ_kernel_handle* out_kernel);

occ_status_t occ_launch_kernel(occ_stream_handle stream, occ_kernel_handle kernel,
                               occ_launch_config_t cfg, void** kernel_args, size_t arg_count);

#ifdef __cplusplus
}
#endif
#endif

```

### `include/occ/occ_plugin.h` (Generic Plug-In & Library-Table Contract)

```c
#ifndef OCC_PLUGIN_H
#define OCC_PLUGIN_H

#include "occ.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OCC_PLUGIN_ABI_VERSION 1u

typedef struct occ_table_request_t {
    const char* table_name;             /* e.g., "math.linalg.v1", "comm.collective.v1" */
    uint32_t min_version;
    const occ_ext_header_t* p_next;
} occ_table_request_t;

typedef struct occ_plugin_vtable_t {
    uint32_t abi_version;
    const char* implementation_tag;     /* Self-reported label; never used to gate loading */

    uint32_t     (*query_extension)(const char* ext_name);
    void*        (*get_proc_address)(const char* symbol_name);
    occ_status_t (*acquire_table)(occ_device_handle device, const occ_table_request_t* req,
                                  void** out_table_struct);

    occ_status_t (*device_create)(uint32_t index, occ_device_handle* out_device);
    void         (*device_destroy)(occ_device_handle device);
    occ_status_t (*stream_create)(occ_device_handle device, occ_stream_handle* out_stream);
    occ_status_t (*stream_synchronize)(occ_stream_handle stream);
    void         (*stream_destroy)(occ_stream_handle stream);
    occ_status_t (*malloc_dev)(occ_device_handle device, size_t bytes, void** out_ptr);
    void         (*free_dev)(occ_device_handle device, void* ptr);
    occ_status_t (*memcpy_h2d_async)(occ_stream_handle stream, void* dst, const void* src, size_t bytes);
    occ_status_t (*memcpy_d2h_async)(occ_stream_handle stream, void* dst, const void* src, size_t bytes);
    occ_status_t (*module_load_payload)(occ_device_handle device, const occ_payload_desc_t* payload,
                                        occ_module_handle* out_module);
    occ_status_t (*kernel_get)(occ_module_handle module, const char* name, occ_kernel_handle* out_kernel);
    occ_status_t (*launch_kernel)(occ_stream_handle stream, occ_kernel_handle kernel,
                                  occ_launch_config_t cfg, void** kernel_args, size_t arg_count);
} occ_plugin_vtable_t;

/* Single discovery entry point exported by any conforming plug-in binary. */
occ_status_t occ_plugin_bind(uint32_t host_abi_version, const occ_ext_header_t* p_next,
                             const occ_plugin_vtable_t** out_vtable);

#ifdef __cplusplus
}
#endif
#endif

```

### `src/loader/plugin_loader.c` (Manifest-Driven Dispatch Skeleton)

```c
#include "occ/occ.h"
#include "occ/occ_plugin.h"
#include <stdlib.h>

typedef struct occ_device_t {
    const occ_plugin_vtable_t* vtable;
    occ_device_handle inner;
} occ_device_t;

typedef struct occ_stream_t {
    const occ_plugin_vtable_t* vtable;
    occ_stream_handle inner;
} occ_stream_t;

/* Reference provider bound via manifest discovery in production (no hardcoded target list). */
extern occ_status_t occ_ref_cpu_plugin_bind(uint32_t host_abi_version,
                                            const occ_ext_header_t* p_next,
                                            const occ_plugin_vtable_t** out_vtable);

static const occ_plugin_vtable_t* g_plugin = NULL;

occ_status_t occ_init(const occ_ext_header_t* p_next, uint32_t* device_count) {
    if (!device_count) return OCC_ERROR_INVALID_ARG;
    /* Production loader scans manifest directories (system/user/env) and calls occ_plugin_bind. */
    occ_status_t st = occ_ref_cpu_plugin_bind(OCC_PLUGIN_ABI_VERSION, p_next, &g_plugin);
    if (st != OCC_SUCCESS || !g_plugin) return OCC_ERROR_UNSUPPORTED;
    *device_count = 1;
    return OCC_SUCCESS;
}

void occ_shutdown(void) {
    g_plugin = NULL;
}

occ_status_t occ_query_extension(uint32_t device_index, const char* ext_name, uint32_t* out_version) {
    (void)device_index;
    if (!g_plugin || !ext_name || !out_version || !g_plugin->query_extension) {
        return OCC_ERROR_INVALID_ARG;
    }
    *out_version = g_plugin->query_extension(ext_name);
    return (*out_version > 0) ? OCC_SUCCESS : OCC_ERROR_UNSUPPORTED;
}

void* occ_get_proc_address(const char* symbol_name) {
    if (!g_plugin || !symbol_name || !g_plugin->get_proc_address) return NULL;
    return g_plugin->get_proc_address(symbol_name);
}

occ_status_t occ_device_create(uint32_t index, occ_device_handle* out_device) {
    if (!g_plugin || !out_device) return OCC_ERROR_INVALID_ARG;
    occ_device_handle inner = NULL;
    occ_status_t st = g_plugin->device_create(index, &inner);
    if (st != OCC_SUCCESS) return st;

    occ_device_t* dev = (occ_device_t*)calloc(1, sizeof(*dev));
    if (!dev) {
        g_plugin->device_destroy(inner);
        return OCC_ERROR_OUT_OF_MEMORY;
    }
    dev->vtable = g_plugin;
    dev->inner = inner;
    *out_device = dev;
    return OCC_SUCCESS;
}

void occ_device_destroy(occ_device_handle device) {
    if (!device) return;
    device->vtable->device_destroy(device->inner);
    free(device);
}

occ_status_t occ_stream_create(occ_device_handle device, occ_stream_handle* out_stream) {
    if (!device || !out_stream) return OCC_ERROR_INVALID_ARG;
    occ_stream_handle inner = NULL;
    occ_status_t st = device->vtable->stream_create(device->inner, &inner);
    if (st != OCC_SUCCESS) return st;

    occ_stream_t* s = (occ_stream_t*)calloc(1, sizeof(*s));
    if (!s) {
        device->vtable->stream_destroy(inner);
        return OCC_ERROR_OUT_OF_MEMORY;
    }
    s->vtable = device->vtable;
    s->inner = inner;
    *out_stream = s;
    return OCC_SUCCESS;
}

occ_status_t occ_stream_synchronize(occ_stream_handle stream) {
    if (!stream) return OCC_ERROR_INVALID_ARG;
    return stream->vtable->stream_synchronize(stream->inner);
}

void occ_stream_destroy(occ_stream_handle stream) {
    if (!stream) return;
    stream->vtable->stream_destroy(stream->inner);
    free(stream);
}

occ_status_t occ_malloc(occ_device_handle device, size_t bytes, void** out_ptr) {
    if (!device || !out_ptr) return OCC_ERROR_INVALID_ARG;
    return device->vtable->malloc_dev(device->inner, bytes, out_ptr);
}

occ_status_t occ_free(occ_device_handle device, void* ptr) {
    if (!device) return OCC_ERROR_INVALID_ARG;
    return device->vtable->free_dev(device->inner, ptr);
}

occ_status_t occ_memcpy_h2d_async(occ_stream_handle stream, void* dst, const void* src, size_t bytes) {
    if (!stream) return OCC_ERROR_INVALID_ARG;
    return stream->vtable->memcpy_h2d_async(stream->inner, dst, src, bytes);
}

occ_status_t occ_memcpy_d2h_async(occ_stream_handle stream, void* dst, const void* src, size_t bytes) {
    if (!stream) return OCC_ERROR_INVALID_ARG;
    return stream->vtable->memcpy_d2h_async(stream->inner, dst, src, bytes);
}

occ_status_t occ_module_load_payload(occ_device_handle device, const occ_payload_desc_t* payload,
                                     occ_module_handle* out_module) {
    if (!device || !payload || !out_module) return OCC_ERROR_INVALID_ARG;
    return device->vtable->module_load_payload(device->inner, payload, out_module);
}

occ_status_t occ_kernel_get(occ_module_handle module, const char* name, occ_kernel_handle* out_kernel) {
    if (!module || !name || !out_kernel || !g_plugin) return OCC_ERROR_INVALID_ARG;
    return g_plugin->kernel_get(module, name, out_kernel);
}

occ_status_t occ_launch_kernel(occ_stream_handle stream, occ_kernel_handle kernel,
                               occ_launch_config_t cfg, void** kernel_args, size_t arg_count) {
    if (!stream || !kernel) return OCC_ERROR_INVALID_ARG;
    return stream->vtable->launch_kernel(stream->inner, kernel, cfg, kernel_args, arg_count);
}

```

### `bindings/cpp/occ.hpp` (RAII Wrapper with Extension & Table Queries)

```cpp
#pragma once
#include "occ/occ.h"
#include "occ/occ_plugin.h"
#include <stdexcept>
#include <string>
#include <utility>

namespace occ {

inline void check(occ_status_t st) {
    if (st != OCC_SUCCESS) {
        throw std::runtime_error("OCC call failed with status " + std::to_string(static_cast<int>(st)));
    }
}

class Device {
public:
    explicit Device(uint32_t idx = 0) { check(occ_device_create(idx, &handle_)); }
    ~Device() { if (handle_) occ_device_destroy(handle_); }
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;
    Device(Device&& o) noexcept : handle_(std::exchange(o.handle_, nullptr)) {}
    occ_device_handle raw() const noexcept { return handle_; }
private:
    occ_device_handle handle_ = nullptr;
};

class Stream {
public:
    explicit Stream(const Device& dev) { check(occ_stream_create(dev.raw(), &handle_)); }
    ~Stream() { if (handle_) occ_stream_destroy(handle_); }
    Stream(const Stream&) = delete;
    Stream& operator=(const Stream&) = delete;
    void sync() const { check(occ_stream_synchronize(handle_)); }
    occ_stream_handle raw() const noexcept { return handle_; }
private:
    occ_stream_handle handle_ = nullptr;
};

} // namespace occ

```

## 4. Porting, Extending & Plug-In Rules

* **Porting:** Applications and compilers emit a multi-payload bundle containing at least one canonical IR format plus optional specialized payloads. Any conforming plug-in can select the best matching `format_tag` or fall back deterministically.
* **Extending:** Hardware capabilities (such as FP8/FP4 scaling, async DMA, or collective fabrics) live in numbered RFC extensions negotiated via `occ_ext_header_t` chains (`required` vs. advisory) and `occ_query_extension`—never as core assumptions.
* **Plugging In:** External implementations register via JSON/TOML manifests exposing `occ_plugin_bind` and optional `acquire_table` function tables (linear algebra, transforms, collectives, custom compiler passes) with no compiled-in vendor list in the loader.
* **Language Bindings:** Python (`ctypes`/`nanobind` + `__dlpack__`), Rust (`bindgen` + `Send`/`Sync` wrappers), and Go (`cgo` + `runtime.Pinner`) bind strictly to `occ.h` and `occ_plugin.h`, resolving extensions and tables lazily.

## 5. Phased Implementation Plan

1. **Phase 0–1 (Months 1–3) — Neutral Spec, Manifest Schema & Reference Runner:** Freeze `occ.h` v1.0 and `occ_plugin.h`, publish the manifest schema and conformance litmus suite, and ship `ref_cpu` + C++/Python wrappers.
2. **Phase 2 (Months 4–7) — Portable IR, Fallback Routing & Pass Plug-Ins:** Implement `portable_ir` lowering, `p_next` validation/fallback rules, and composable MLIR/StableHLO compiler pass hooks.
3. **Phase 3 (Months 8–12) — Plug-In SDK, Table Registry & Bindings:** Deliver `plugin_template`, `acquire_table` conventions, DLPack zero-copy interop, Rust/Go bindings, and external conformance CI for third-party providers.
4. **Phase 4 (Months 12+) — Extension Graduation & Profiling:** Establish the RFC-to-conformance graduation path for optional profiles, multi-payload caching, and vendor-neutral trace/sanitizer schemas.