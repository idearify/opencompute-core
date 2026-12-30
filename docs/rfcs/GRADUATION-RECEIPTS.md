# Extension Graduation Receipts

This log records concrete, auditable receipts showing how real-world hardware features evolve from private vendor experiments (`x.*`) into experimental RFCs (`occ.exp.*`) and finally into tested optional conformance profiles (`occ.ext.*`).

Publishing graduation receipts proves to silicon teams and framework maintainers that OCC is **not locked to any incumbent's private roadmap**—anyone can propose, implement, verify, and standardize a feature.

---

## Receipt #0001 — `occ.ext.fp8_fp4` (Block-Scaled FP8 & FP4 Microscaling)

- **Origin Proposal:** [RFC-0001](0001-fp8-fp4-scaling.md)
- **Previous Namespaces:** `x.<vendor>.mx_fp8` → `occ.exp.fp8_fp4` → **`occ.ext.fp8_fp4` (Target `EXT`)**
- **Allocated `struct_type`:** `OCC_EXT_TYPE_FP8_SCALING` (`0x00010003u`)
- **Current Status:** `EXP` — Reference provider complete; awaiting 2nd independent hardware CI receipt for `EXT` vote.

### Evidence Required for Graduation (`EXP` → `EXT`)

| Requirement | Evidence Artifact | Status |
| --- | --- | --- |
| Normative `p_next` descriptor frozen | `include/occ/occ_ext.h` (`occ_ext_fp8_scaling_t`) | Complete |
| Fallback contract (`required=0` vs `required=1`) | `tests/conformance/core/test_abi_and_pnext.c` | Complete |
| Reference software implementation (`occ.ref_cpu`) | `src/plugins/ref_cpu/ref_cpu_plugin.c` (`query_extension` returns `1`) | Complete |
| Manifest schema declaration | `schemas/provider-manifest.schema.json` + `ref_cpu.json` | Complete |
| Essential patent / IP disclosure | `PATENT-GRANT.md` + RFC PR checklist | Complete |
| 2nd independent hardware/runtime CI receipt | *Open — submit via Provider Submission issue template* | Pending |
| TSC 2/3 supermajority vote record | *Recorded publicly after 2nd CI receipt* | Pending |

### How to File a New Receipt

When a second independent provider passes your extension's conformance tests:
1. Open a PR appending a receipt section to this file (`Receipt #000N`).
2. Attach the `conformance-report.json` emitted by `tools/conformance_badge.py` from **both** independent providers.
3. Include links to the public essential-patent disclosure and the TSC vote tally (`quorum`, `approve`, `abstain`, affiliated entities represented).
