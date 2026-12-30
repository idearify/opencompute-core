# Guide — Running the Conformance Suite

The OCC Conformance Suite verifies that a runtime loader, compiler pipeline, or third-party hardware plug-in complies with the **OCC-Core 1.0** specification.

## 1. Suite Structure

```text
tests/conformance/
├── core/
│   ├── test_lifecycle.c               # Init/shutdown, manifest discovery, device info
│   ├── test_memory_and_execution.c    # Alloc, H2D/D2H, kernels, memory-ordering litmus
│   └── test_abi_and_pnext.c           # Required vs advisory p_next, NULL safety
├── extensions/
│   └── test_extensions_and_tables.c   # query_extension, math.linalg.v1, events, pools, graphs
├── portability/
│   └── test_payload_fallback.c        # Multi-payload bundle fallback + compiler pipeline
├── test_cpp_binding.cpp               # C++20 RAII wrapper validation
└── test_python_binding.py             # Schema validation, Python ctypes + DLPack zero-copy
```

## 2. Running Against the Built-In Reference & Portable IR Providers

```powershell
# Configure & build
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release

# Run C/C++ conformance tests via CTest
ctest --test-dir build -C Release --output-on-failure

# Run Python binding, DLPack & JSON Schema tests
$env:OCC_LIB_PATH = "$PWD\build\bin\Release\occ.dll"
$env:OCC_MANIFEST_DIRS = "$PWD\build\bin\Release\manifests"
$env:PYTHONPATH = "$PWD\bindings\python"
python -m pytest tests/conformance/test_python_binding.py -v
```

## 3. Running Against a Third-Party Provider Manifest

To certify your own plug-in `.dll` / `.so` / `.dylib` without recompiling the test suite:

1. Validate your manifest JSON against `schemas/provider-manifest.schema.json`.
2. Place only your manifest file in an isolated directory (e.g., `./my_manifests/`).
3. Run CTest with `OCC_MANIFEST_DIRS` overridden:
   ```bash
   OCC_MANIFEST_DIRS=/path/to/my_manifests ctest --test-dir build -C Release --output-on-failure
   ```

## 4. Expected Outcomes

- **100% pass** on `core/` and `portability/` qualifies for **OCC-Conformant 1.0 Core**.
- **100% pass** on each advertised extension in `extensions/` qualifies for the corresponding optional extension badge.
