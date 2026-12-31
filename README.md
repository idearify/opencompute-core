# OpenCompute Core (OCC)

**A vendor-neutral, royalty-free, manifest-driven accelerated computing standard, runtime, compiler pass pipeline, and multi-language SDK.**

[![ABI Version](https://img.shields.io/badge/OCC%20ABI-1.0-76e000)](#c-abi-and-architecture)
[![Conformance](https://img.shields.io/badge/OCC--Conformant%201.0-CI%20Automated-76e000)](.github/workflows/conformance.yml)
[![Supply Chain](https://img.shields.io/badge/SBOM-SPDX%202.3%20%7C%20CycloneDX%201.5-38bdf8)](tools/generate_sbom.py)
[![License](https://img.shields.io/badge/License-Apache--2.0-38bdf8)](LICENSE)
[![Discovery](https://img.shields.io/badge/Discovery-Zero%20Vendor%20List-00e599)](docs/spec/03-plugin-discovery.md)
[![Interop](https://img.shields.io/badge/Tensor%20Interop-DLPack-f59e0b)](bindings/python/opencompute/dlpack.py)

OpenCompute Core (OCC) provides a CUDA-like parallel programming model **without locking applications to a single silicon vendor**. Instead of hardcoding hardware adapters into a monolithic runtime, OCC composes open standards (**MLIR**, **StableHLO**, **SPIR-V**, **LLVM**, **DLPack**) behind:

- A **frozen, minimal C ABI** (`include/occ/occ.h`) with opaque handles and `occ_ext_header_t` `p_next` extension chaining.
- **Zero-vendor-list, manifest-driven ICD/plug-in discovery** (`schemas/provider-manifest.schema.json` + single `occ_plugin_bind` entry point).
- **Tagged multi-payload envelopes** (`occ_payload_desc_t`) with deterministic fallback routing (`occ_module_load_bundle`).
- **Composable compiler passes** (`ir.validate`, `ir.fuse_fma`, `ir.lower_pir`, `ir.emit_mlir`).
- **Versioned library function tables** (`math.linalg.v1`, `comm.collective.v1`) acquired lazily via `occ_acquire_table`.
- **Idiomatic bindings** for **C17**, **C++17/20**, **Python (+ zero-copy DLPack)**, **Rust**, and **Go**.

---

## Architecture

```mermaid
flowchart TD
    B["Language Bindings & Frameworks\nC17 | C++20 | Python + DLPack | Rust | Go"]
    ABI["Core C ABI (include/occ/occ.h v1.0)\nOpaque Handles • p_next Chains • Status Codes"]
    RT["Runtime Services & Router\nEvents • Memory Pools • Capture Graphs • Bundle Fallback"]
    COMP["Compiler Pass Pipeline\nir.validate → ir.fuse_fma → ir.lower_pir / ir.emit_mlir"]
    LOAD["Manifest-Driven Loader (Zero Vendor List)\nScans OCC_MANIFEST_DIRS → Calls occ_plugin_bind"]
    P1["occ.ref_cpu\n(occ.ir.v1 Interpreter)"]
    P2["occ.portable_ir\n(occ.pir.v1 Bytecode VM)"]
    P3["Your Custom Silicon ICD\n(Native ISA + acquire_table)"]

    B --> ABI
    ABI --> RT
    ABI --> COMP
    RT --> LOAD
    LOAD --> P1
    LOAD --> P2
    LOAD --> P3
```

---

## Same Workload, Two Backends (Zero Code Changes)

Run the exact same kernel across every manifest-discovered backend without changing application code:

```python
import numpy as np
from opencompute import run_across_all_backends

a = np.linspace(0.0, 10.0, 65536, dtype=np.float32)
b = np.linspace(1.0, 5.0, 65536, dtype=np.float32)
c = np.linspace(-2.0, 3.0, 65536, dtype=np.float32)

for r in run_across_all_backends("fma", a, b, c):
    print(f"{r.provider_id:<18} {r.elapsed_ms:6.3f} ms  max_diff={r.max_abs_diff:.2e}")
```

### Run the Built-In Parity Demo

**Windows (PowerShell):**

```powershell
$env:OCC_LIB_PATH = "$PWD\build\bin\Release\occ.dll"
$env:OCC_MANIFEST_DIRS = "$PWD\build\bin\Release\manifests"
$env:PYTHONPATH = "$PWD\bindings\python"
python examples/benchmarks/multi_backend_bench.py
```

**Linux / macOS:**

```bash
OCC_LIB_PATH="$PWD/build/bin/libocc.so" \
OCC_MANIFEST_DIRS="$PWD/build/bin/manifests" \
PYTHONPATH="$PWD/bindings/python" \
python3 examples/benchmarks/multi_backend_bench.py
```

**Sample Output** *(both bundled v1 providers are `[CPU/IR]` reference/VM backends)*:

```text
Operation: fma
      Size  Provider ID          Tag                           ms    Max Diff  Note
  --------------------------------------------------------------------------
      1024  occ.ref_cpu          occ-ref-cpu/1.0            0.194    0.00e+00  OK (ref) [CPU/IR]
      1024  occ.portable_ir      occ-portable-ir/1.0        0.112    0.00e+00  OK (parity) [CPU/IR]
     16384  occ.ref_cpu          occ-ref-cpu/1.0            0.935    0.00e+00  OK (ref) [CPU/IR]
     16384  occ.portable_ir      occ-portable-ir/1.0        0.771    0.00e+00  OK (parity) [CPU/IR]
     65536  occ.ref_cpu          occ-ref-cpu/1.0            1.751    0.00e+00  OK (ref) [CPU/IR]
     65536  occ.portable_ir      occ-portable-ir/1.0        1.814    0.00e+00  OK (parity) [CPU/IR]

Summary: ALL BACKENDS MATCH WITHIN 1e-5
```

- For the C multi-payload bundle fallback proof (`x.unknown.vendor_bin` → `occ.pir.v1` → `occ.ir.v1`), see [`tests/conformance/portability/test_payload_fallback.c`](tests/conformance/portability/test_payload_fallback.c).
- Point `OCC_MANIFEST_DIRS` at any external plug-in manifest directory (e.g., third-party GPU, TPU, or NPU providers) and the exact same code discovers and runs on the new backends automatically.

---

## Repository Layout

```text
opencompute-core/
├── charter/
│   ├── governance.md                    # Neutral TSC governance, quorum, reciprocal IP
│   ├── extension-policy.md              # Naming tiers (EXP/EXT/CORE), struct_type registry
│   └── conformance-policy.md            # Mandatory Core vs. Optional Extension compliance
├── docs/
│   ├── spec/
│   │   ├── 01-memory-and-execution.md   # Grids, tiles, subgroups, fences, streams, traps
│   │   ├── 02-abi-and-handles.md        # C ABI stability, p_next chaining, errors
│   │   ├── 03-plugin-discovery.md       # Manifest-driven discovery & acquire_table
│   │   ├── 04-ir-and-payloads.md        # occ.ir.v1, occ.pir.v1, multi-payload bundles
│   │   └── 05-porting-and-lowering.md   # Composable passes & library function tables
│   ├── guides/
│   │   ├── porting-kernels.md           # Porting CUDA/HIP/SYCL kernels to OCC
│   │   └── conformance-suite.md         # Certifying third-party providers
│   └── rfcs/
│       ├── 0001-fp8-fp4-scaling.md      # Block-scaled FP8/FP4 microscaling (EXP)
│       ├── 0002-async-dma-and-tma.md    # Async tensor/tile DMA & barriers (EXP)
│       └── 0003-collective-fabrics.md   # comm.collective.v1 & fabric extension (EXP)
├── schemas/
│   └── provider-manifest.schema.json    # JSON Schema Draft 2020-12 manifest contract
├── include/occ/
│   ├── occ.h                            # Core C ABI + p_next + bundle + acquire_table
│   ├── occ_plugin.h                     # Plug-in vtable & single occ_plugin_bind contract
│   └── occ_ext.h                        # Extensions, events, pools, graphs, compiler API
├── src/
│   ├── loader/                          # JSON manifest parser, dynlib loader, dispatcher
│   ├── runtime/                         # p_next validator, events, pools, graphs, router
│   ├── compiler/                        # occ.ir.v1 parser, VM, FMA fusion, PIR/MLIR emit
│   └── plugins/
│       ├── ref_cpu/                     # Spec-only reference CPU interpreter plug-in
│       ├── portable_ir/                 # Portable bytecode VM backend plug-in
│       └── plugin_template/             # Standalone bring-up kit for new accelerators
├── bindings/
│   ├── cpp/occ.hpp                      # Header-only C++17/20 RAII wrapper
│   ├── python/                          # ctypes bindings + DLPack zero-copy interop
│   ├── rust/                            # occ-sys + safe Send/Sync Rust crate workspace
│   └── go/                              # cgo bindings with runtime.Pinner safety
├── tests/conformance/
│   ├── core/                            # Lifecycle, memory-ordering litmus, ABI & p_next
│   ├── extensions/                      # Tables, events, memory pool, capture graphs
│   ├── portability/                     # Multi-payload fallback + compiler pipeline
│   ├── test_cpp_binding.cpp             # C++20 RAII integration test
│   └── test_python_binding.py           # Schema validation + Python + DLPack pytest suite
├── website/                             # CUDA-Zone-inspired developer portal landing page
├── CMakeLists.txt
└── LICENSE                              # Apache License 2.0
```

---

## Build & Install

### Prerequisites

- **CMake 3.16+**
- **C11 / C++17 compiler** (MSVC / Visual Studio 2022 on Windows, GCC or Clang on Linux/macOS)
- **Optional:** Python 3.9+ (`numpy`, `pytest`, `jsonschema`), Rust (`cargo`), Go 1.21+

### Windows (PowerShell + MSVC)

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Artifacts produced in `build/bin/Release/`:
- `occ.dll` — Core loader, runtime services, and compiler pass pipeline
- `occ_plugin_ref_cpu.dll` — Reference CPU interpreter plug-in
- `occ_plugin_portable_ir.dll` — Portable IR bytecode VM plug-in
- `occ_plugin_template.dll` — Accelerator bring-up skeleton
- `manifests/ref_cpu.json` & `manifests/portable_ir.json` — Auto-generated provider manifests

### Linux / macOS

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

---

## Quickstart Examples

### 1. C17 (`occ/occ.h`)

```c
#include "occ/occ.h"
#include <stdio.h>
#include <string.h>

static const char* kVecAddIR =
    "OCC_IR_V1\n"
    "KERNEL vec_add(a, b, out, n)\n"
    "  LET gid = GLOBAL_ID_X\n"
    "  IF_GE gid n RET\n"
    "  LOAD r0 a gid\n"
    "  LOAD r1 b gid\n"
    "  ADD r2 r0 r1\n"
    "  STORE out gid r2\n"
    "END\n";

int main(void) {
    uint32_t device_count = 0, n = 128;
    float h_a[128], h_b[128], h_out[128] = {0};
    for (uint32_t i = 0; i < n; ++i) { h_a[i] = (float)i; h_b[i] = 2.0f * (float)i; }

    occ_init(NULL, &device_count);
    occ_device_handle dev = NULL;
    occ_stream_handle stream = NULL;
    occ_device_create(0, &dev);
    occ_stream_create(dev, &stream);

    void *d_a = NULL, *d_b = NULL, *d_out = NULL;
    occ_malloc(dev, n * sizeof(float), &d_a);
    occ_malloc(dev, n * sizeof(float), &d_b);
    occ_malloc(dev, n * sizeof(float), &d_out);

    occ_memcpy_h2d_async(stream, d_a, h_a, n * sizeof(float));
    occ_memcpy_h2d_async(stream, d_b, h_b, n * sizeof(float));

    occ_payload_desc_t payload = { "occ.ir.v1", kVecAddIR, strlen(kVecAddIR), NULL };
    occ_module_handle mod = NULL;
    occ_kernel_handle kern = NULL;
    occ_module_load_payload(dev, &payload, &mod);
    occ_kernel_get(mod, "vec_add", &kern);

    occ_launch_config_t cfg = { 4, 1, 1, 32, 1, 1, 0, NULL };
    void* args[] = { &d_a, &d_b, &d_out, &n };
    occ_launch_kernel(stream, kern, cfg, args, 4);

    occ_memcpy_d2h_async(stream, h_out, d_out, n * sizeof(float));
    occ_stream_synchronize(stream);
    printf("out[10] = %.1f (expected 30.0)\n", h_out[10]);

    occ_kernel_destroy(kern);
    occ_module_destroy(mod);
    occ_free(dev, d_out); occ_free(dev, d_b); occ_free(dev, d_a);
    occ_stream_destroy(stream);
    occ_device_destroy(dev);
    occ_shutdown();
    return 0;
}
```

### 2. C++20 RAII (`bindings/cpp/occ.hpp`)

```cpp
#include "occ.hpp"
#include <iostream>
#include <vector>

int main() {
    occ::Runtime rt;
    occ::Device dev(0);
    occ::Stream stream(dev);

    uint32_t n = 64;
    std::vector<float> a(n, 2.0f), b(n, 5.0f), out(n, 0.0f);
    occ::Buffer<float> d_a(dev, n), d_b(dev, n), d_out(dev, n);
    d_a.copy_from_host(stream, a);
    d_b.copy_from_host(stream, b);

    occ_payload_desc_t p{ "occ.ir.v1", ir_text, ir_len, nullptr };
    occ::Module mod(dev, p);
    occ::Kernel k = mod.kernel("vec_add");

    occ_launch_config_t cfg{ 2, 1, 1, 32, 1, 1, 0, nullptr };
    void* args[] = { d_a.raw_addr(), d_b.raw_addr(), d_out.raw_addr(), &n };
    k.launch(stream, cfg, args, 4);
    d_out.copy_to_host(stream, out);
    stream.sync();

    auto* linalg = dev.acquire_table<occ_math_linalg_v1_t>("math.linalg.v1");
    std::cout << "math.linalg.v1 ready (version=" << linalg->table_version << ")\n";
}
```

### 3. Python + Zero-Copy DLPack (`bindings/python/`)

```powershell
$env:OCC_LIB_PATH = "$PWD\build\bin\Release\occ.dll"
$env:OCC_MANIFEST_DIRS = "$PWD\build\bin\Release\manifests"
$env:PYTHONPATH = "$PWD\bindings\python"
python bindings/python/examples/vec_add_dlpack.py
```

```python
import numpy as np
from opencompute import LaunchConfig, Runtime

with Runtime() as rt, rt.create_device(0) as dev, dev.create_stream() as stream:
    n = 1024
    a = np.linspace(0.0, 10.0, n, dtype=np.float32)
    b = np.linspace(1.0, 5.0, n, dtype=np.float32)
    with dev.alloc((n,)) as da, dev.alloc((n,)) as db, dev.alloc((n,)) as dout:
        da.copy_from_bytes(stream, a)
        db.copy_from_bytes(stream, b)
        with dev.load_module("occ.ir.v1", VEC_ADD_IR) as mod, mod.kernel("vec_add") as k:
            k.launch(stream, LaunchConfig(grid=(8, 1, 1), block=(128, 1, 1)), [da, db, dout, n])
        stream.sync()
        out_np = np.from_dlpack(dout)  # Zero-copy DLPack view!
```

### 4. Rust (`bindings/rust/`)

```bash
cargo check --manifest-path bindings/rust/Cargo.toml
# Run example (with occ.dll / libocc.so on PATH / LD_LIBRARY_PATH):
cargo run --manifest-path bindings/rust/Cargo.toml --example vec_add
```

### 5. Go (`bindings/go/`)

```bash
cd bindings/go
go run ./examples
```

---

## Compiler Pass Pipeline & Multi-Payload Fallback

OCC includes a composable compiler pass pipeline (`occ_pipeline_*`) that transforms canonical `occ.ir.v1` kernels into fused IR, binary `occ.pir.v1` bytecode, or MLIR dialect text:

```c
occ_pipeline_handle pipe = NULL;
occ_pipeline_create(&pipe);
occ_pipeline_add_builtin(pipe, "ir.validate");
occ_pipeline_add_builtin(pipe, "ir.fuse_fma");   /* MUL + ADD -> FMA */
occ_pipeline_add_builtin(pipe, "ir.lower_pir");  /* emits "occ.pir.v1" */

occ_ir_buffer_t in = { ir_src, strlen(ir_src), "occ.ir.v1" }, pir = {0};
occ_pipeline_run(pipe, &in, &pir);

/* Ship native + portable + text fallback in one bundle */
occ_payload_desc_t bundle[] = {
    { "x.custom.isa",  native_bytes, native_size, NULL },
    { "occ.pir.v1",    pir.data,     pir.size,    NULL },
    { "occ.ir.v1",     ir_src,       strlen(ir_src), NULL },
};
size_t selected = 0;
occ_module_load_bundle(dev, bundle, 3, &mod, &selected);
```

- On **`occ.portable_ir`**, `selected == 1` (`occ.pir.v1`).
- On **`occ.ref_cpu`**, `selected == 2` (`occ.ir.v1`).
- If an unsupported payload is followed by none matching, `occ_module_load_bundle` returns `OCC_ERROR_INCOMPATIBLE_PAYLOAD`.

---

## Writing a Custom Hardware Plug-In

The OCC loader contains **zero hardcoded vendor names**. To add a new CPU, GPU, NPU, DSP, or FPGA backend:

1. Copy [`src/plugins/plugin_template/`](src/plugins/plugin_template/).
2. Implement the `occ_plugin_vtable_t` hooks and export the single discovery symbol:
   ```c
   OCC_PLUGIN_EXPORT occ_status_t occ_plugin_bind(
       uint32_t host_abi_version,
       const occ_ext_header_t* p_next,
       const occ_plugin_vtable_t** out_vtable);
   ```
3. Author a JSON manifest validated against [`schemas/provider-manifest.schema.json`](schemas/provider-manifest.schema.json).
4. Point `OCC_MANIFEST_DIRS` at your manifest directory (use `;` on Windows, `:` on POSIX) and run the conformance suite.

---

## Running the Conformance Suite

### C & C++ Tests (CTest)

```powershell
ctest --test-dir build -C Release --output-on-failure
```

| Test Binary | Verifies |
| --- | --- |
| `test_lifecycle` | Manifest discovery of multiple providers, `occ_device_get_info`, re-init safety |
| `test_memory_and_execution` | Alloc, async H2D/D2H, `vec_add`, `saxpy`, chained memory-ordering litmus test |
| `test_abi_and_pnext` | Advisory skip, required fail (`OCC_ERROR_UNSUPPORTED`), cycle guard, NULL safety |
| `test_extensions_and_tables` | `occ_query_extension`, `math.linalg.v1`, `comm.collective.v1`, events, pools, graphs |
| `test_payload_fallback` | `ir.fuse_fma`, `ir.emit_mlir`, `ir.lower_pir`, bundle fallback on both providers |
| `test_cpp_binding` | End-to-end C++20 RAII wrapper & `acquire_table<T>()` |

### Python, DLPack & Manifest Schema Suite (`pytest`)

```powershell
$env:OCC_LIB_PATH = "$PWD\build\bin\Release\occ.dll"
$env:OCC_MANIFEST_DIRS = "$PWD\build\bin\Release\manifests"
$env:PYTHONPATH = "$PWD\bindings\python"
python -m pytest tests/conformance/test_python_binding.py -v
```

---

## Developer Portal Landing Page

Open [`website/index.html`](website/index.html) directly in a browser, or serve it locally:

```powershell
python -m http.server 8080 --directory website
# Visit http://localhost:8080
```

Features included in the landing page (inspired by [NVIDIA CUDA Zone](https://developer.nvidia.com/cuda)):
- Animated HTML5 Canvas parallel compute-grid hero & Quick Links strip
- Interactive **Toolkit Matrix** (Language × OS × Plug-In) with 1-click Copy
- Interactive **5-Layer Architecture Explorer**
- **Workloads & Use Cases** tabs (AI & LLMs, HPC, Custom Silicon, Zero-Copy DLPack)
- Live **Multi-Payload & `p_next` Dispatch Simulator** with JSON manifest generator

---

## Contributing & Community Ecosystem

OpenCompute Core is built to be forked, adapted, extended, and ported across hardware generations. Whether you want to submit changes upstream or publish an independent variant for a specific GPU, NPU, DSP, or FPGA architecture, community contributions are welcome under the [Apache License 2.0](LICENSE).

### Ways to Contribute

- **Vendor- & Architecture-Specific Backends (Plug-Ins or Variants):** Build dedicated backends for specific accelerator families—such as **Vulkan/SPIR-V**, **OpenCL**, **ROCm/HIP**, **Metal**, **oneAPI/Level Zero**, **CUDA/PTX bridges**, **WebGPU**, or custom silicon/NPUs—by copying [`src/plugins/plugin_template/`](src/plugins/plugin_template/). Ship a declarative JSON manifest conforming to [`schemas/provider-manifest.schema.json`](schemas/provider-manifest.schema.json) and export `occ_plugin_bind`. Keep vendor-specific assumptions inside your plug-in or variant so the core OCC loader stays completely vendor-neutral.
- **Extensions & RFCs (`p_next` & `acquire_table`):** Prototype experimental or vendor-namespaced capabilities using `x.<reverse-domain>.<name>` or `occ.exp.<name>`, or propose cross-vendor standards (such as new quantization formats, async DMA primitives, or collective tables) by opening a numbered RFC in [`docs/rfcs/`](docs/rfcs/). See [charter/extension-policy.md](charter/extension-policy.md) for naming, `struct_type` allocation, and `EXP` → `EXT` → `CORE` graduation rules.
- **Compiler Passes & IR Lowerings:** Contribute custom optimization, tiling, fusion, or lowering passes (MLIR, StableHLO, SPIR-V, LLVM, or ISA emitters) registered through `occ_pipeline_add_pass`.
- **Language Bindings, Tooling & Conformance Tests:** Improve existing bindings (`C++`, `Python + DLPack`, `Rust`, `Go`), build new language bindings (e.g., Zig, Julia, Swift, C#), expand the landing page in [`website/`](website/), or add litmus and edge-case tests in [`tests/conformance/`](tests/conformance/).

### GitHub Contribution Workflow

1. **Fork & Branch:** Fork the repository on GitHub and create a focused branch (e.g., `feat/vulkan-backend`, `rfc/0004-sparse-mma`, or `fix/dlpack-strides`).
2. **Implement & Document:** Add code, update relevant specs/guides/RFCs, and ensure any new provider manifest validates against [`schemas/provider-manifest.schema.json`](schemas/provider-manifest.schema.json).
3. **Verify Locally:** Run the C/C++ conformance suite (`ctest --test-dir build -C Release --output-on-failure`) and the Python/DLPack/schema suite (`python -m pytest tests/conformance/test_python_binding.py -v`). If targeting a custom plug-in, run with `OCC_MANIFEST_DIRS` pointing to your manifest directory.
4. **Open a Pull Request:** Describe the motivation, target hardware/platform (if applicable), and test results.

**Pull Request Checklist**
- Core C ABI stability in [`include/occ/occ.h`](include/occ/occ.h) is preserved (new capabilities use `p_next` or `acquire_table`).
- Zero hardcoded vendor names, PCI IDs, or proprietary binary checks are added to [`src/loader/`](src/loader/).
- Manifest JSON validates cleanly against [`schemas/provider-manifest.schema.json`](schemas/provider-manifest.schema.json).
- All relevant conformance tests pass (or new tests are included for new behavior).

### Publishing Independent Variants & Plug-Ins

You do **not** need to merge a hardware backend or specialized fork into this repository for it to work with OCC applications. Any independent GitHub repository or release package that exports `occ_plugin_bind` and provides a valid manifest JSON can be loaded dynamically via `OCC_MANIFEST_DIRS`.

If you publish an OCC variant, GPU/accelerator plug-in, compiler pass pack, or language binding, share it in **GitHub Discussions** or open an **Issue** with your repository link, supported `format_tag`s, extensions, and conformance test results so the community can discover and test it.

---

## Adoption, Security & Supply Chain

OpenCompute Core pairs its technical ABI with industry-ready legal neutrality, automated conformance, zero-rewrite bridges, and verifiable release hygiene:

- **Legal & Governance Neutrality:** [Apache License 2.0](LICENSE) • [Patent Non-Assertion Grant](PATENT-GRANT.md) • [Code of Conduct](CODE_OF_CONDUCT.md) • [Neutral Foundation Transition Plan](charter/foundation-transition.md)
- **Security & SBOM Hygiene:** [SECURITY.md](SECURITY.md) (CVE disclosure SLAs) • [`tools/generate_sbom.py`](tools/generate_sbom.py) (**SPDX 2.3**, **CycloneDX 1.5**, **SHA-256**) • [Release Provenance Workflow](.github/workflows/release-supply-chain.yml)
- **Zero-Rewrite Bridges & Multi-Target Proof:** `opencompute.vec_add`, `saxpy`, `fma`, and `run_across_all_backends` ([adapters.py](bindings/python/opencompute/adapters.py)) • [Multi-Backend Benchmark Demo](examples/benchmarks/multi_backend_bench.py)
- **Automated Conformance & Reproducible Container:** [`tools/conformance_badge.py`](tools/conformance_badge.py) (JSON report + shields.io endpoint + SVG badge) • [Cross-Platform CI Matrix](.github/workflows/conformance.yml) • [`Dockerfile.conformance`](Dockerfile.conformance)
- **Community, Diffs & Graduation Path:** [CONTRIBUTING.md](CONTRIBUTING.md) • [Issue & PR Templates](.github/ISSUE_TEMPLATE/) • [Side-by-Side Porting Diffs & Overhead](docs/guides/porting-diffs-and-overhead.md) • [Extension Graduation Receipts](docs/rfcs/GRADUATION-RECEIPTS.md) • [4-Stage Adoption Roadmap & Plugfests](docs/ADOPTION-ROADMAP.md)

---

## Governance, Extensions & License

- **Governance Charter:** [charter/governance.md](charter/governance.md) (vendor-neutral TSC, ≤ 33% single-entity cap, reciprocal royalty-free IP grant)
- **Extension Policy:** [charter/extension-policy.md](charter/extension-policy.md) (`EXP` → `EXT` → `CORE` tiers, `struct_type` registry)
- **Conformance Policy:** [charter/conformance-policy.md](charter/conformance-policy.md)
- **Extension RFCs:** [RFC-0001 FP8/FP4](docs/rfcs/0001-fp8-fp4-scaling.md) • [RFC-0002 Async DMA](docs/rfcs/0002-async-dma-and-tma.md) • [RFC-0003 Collectives](docs/rfcs/0003-collective-fabrics.md)
- **License:** [Apache License 2.0](LICENSE)
