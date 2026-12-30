# Contributing to OpenCompute Core (OCC)

Thank you for helping build a vendor-neutral, royalty-free accelerated computing standard! Whether you are fixing a typo, reporting a conformance bug, writing a new GPU/NPU/FPGA plug-in, or drafting an RFC, this guide gets you running in under 3 minutes.

Please read our [Code of Conduct](CODE_OF_CONDUCT.md) and [Patent Non-Assertion Grant](PATENT-GRANT.md) before submitting contributions.

## 1. Local Build & Test (3 Minutes)

### Windows (MSVC)
```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

### Linux / macOS
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

### Python, DLPack & Schema Tests
```bash
# POSIX
OCC_LIB_PATH="$PWD/build/bin/libocc.so" \
OCC_MANIFEST_DIRS="$PWD/build/bin/manifests" \
PYTHONPATH="$PWD/bindings/python" \
PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 \
python -m pytest tests/conformance/test_python_binding.py -v
```

### Full Conformance Badge Report
```bash
python tools/conformance_badge.py --build-dir build --config Release
```

## 2. Good First Issues

Looking for an approachable place to start? Look for the `good first issue` label in:
- **Docs & Porting Diffs:** Add side-by-side CUDA/HIP/SYCL-to-OCC examples in `docs/guides/`.
- **Minimal Reproducers:** Turn subtle edge cases into focused tests under `tests/conformance/`.
- **Compiler Passes & IR Opcodes:** Add unit tests or diagnostic checks in `src/compiler/`.
- **Language Bindings:** Improve ergonomics, type annotations, or examples in `bindings/`.
- **Independent Plug-Ins:** Prototype a Vulkan/SPIR-V, OpenCL, ROCm/HIP, Metal, or custom NPU backend from `src/plugins/plugin_template/`.

## 3. Non-Negotiable Architecture Rules

Every pull request MUST preserve these invariants:
1. **Frozen Core ABI:** Do not break existing signatures or struct layouts in [`include/occ/occ.h`](include/occ/occ.h). Add optional features via `p_next` extension structs or `occ_acquire_table()`.
2. **Zero Vendor Allow-Lists:** Never add hardcoded vendor names, PCI IDs, or proprietary binary checks to [`src/loader/`](src/loader/).
3. **Manifest Schema Compliance:** Every manifest JSON must validate against [`schemas/provider-manifest.schema.json`](schemas/provider-manifest.schema.json).
4. **Conformance First:** Any new opcode, runtime service, or extension needs reproducible tests in `tests/conformance/`.

## 4. Proposing Extensions & Hardware Backends

- **Vendor-specific experiments:** Use the `x.<reverse-domain>.<name>` namespace—no TSC approval needed.
- **Cross-vendor extensions:** Open an issue using the **RFC Proposal** template and draft `docs/rfcs/NNNN-<slug>.md`. See [`charter/extension-policy.md`](charter/extension-policy.md) and [`docs/rfcs/GRADUATION-RECEIPTS.md`](docs/rfcs/GRADUATION-RECEIPTS.md).
- **Standalone plug-ins & variants:** You do **not** need to merge a backend into core for OCC apps to load it. Use the **Provider Submission** issue template to share your repo and conformance badge!

## 5. Licensing & IP

By submitting a pull request, you agree that your contribution is licensed under the [Apache License 2.0](LICENSE) and covered by [PATENT-GRANT.md](PATENT-GRANT.md).
