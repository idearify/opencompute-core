# Security Policy & Coordinated Disclosure

OpenCompute Core (OCC) takes supply-chain integrity, memory safety, and coordinated vulnerability disclosure seriously.

## Supported Versions

| Version | Status | Security Fixes |
| --- | --- | --- |
| `1.x` (`OCC-Core-1.0`) | Supported | Active (critical & high severity) |
| Experimental RFCs (`occ.exp.*`) | Best-effort | Patched on `main` |

## Security Scope

High-priority security boundaries in this repository:
- **Manifest Discovery & Dynamic Loading (`src/loader/`):** Path traversal, symlink/DLL hijacking, malformed JSON parsing, untrusted `OCC_MANIFEST_DIRS` handling.
- **IR Parser & Portable Bytecode VM (`src/compiler/`):** Out-of-bounds buffer indexing, integer overflows, malformed `occ.pir.v1` magic/headers, `p_next` cycle exhaustion.
- **Language Bindings (`bindings/`):** Memory lifetime errors, FFI pointer safety, DLPack `PyCapsule` ownership/double-free handling.

## Reporting a Vulnerability

**Do not open a public GitHub Issue for unpatched security vulnerabilities.**

Please report vulnerabilities privately using **GitHub Security Advisories**:
1. Open the repository's **Security** tab on GitHub and click **"Report a vulnerability"**.
2. Include:
   - Affected commit/release version and OS/architecture.
   - Component (`loader`, `manifest_parser`, `ir_vm`, `ref_cpu`, `portable_ir`, or binding name).
   - Minimal reproducer (e.g., crafted manifest JSON, `occ.ir.v1` snippet, or `occ.pir.v1` bytes).
   - Impact assessment (crash, memory corruption, arbitrary library load, privilege escalation).

### Response SLAs

| Stage | Target SLA |
| --- | --- |
| Initial acknowledgement | **2 business days** |
| Triage & severity assignment (CVSS) | **5 business days** |
| Fix & advisory draft (Critical / High) | **30 days** |
| Public CVE disclosure | Coordinated with reporter after patch release |

## Supply-Chain Verification (SBOM & Checksums)

Every tagged release publishes:
- **SPDX 2.3 JSON** (`sbom.spdx.json`)
- **CycloneDX 1.5 JSON** (`sbom.cdx.json`)
- **SHA-256 Checksums** (`SHA256SUMS.txt`)
- **GitHub Build Provenance Attestations** (SLSA-compatible)

Generate and verify locally:
```bash
python tools/generate_sbom.py --build-dir build/bin/Release --output-dir build/supply-chain
```
