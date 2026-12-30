# OpenCompute Core (OCC) Governance Charter

## 1. Mission & Neutrality Principles

**OpenCompute Core (OCC)** is a vendor-neutral, royalty-free open standard and reference runtime for heterogeneous parallel computing. OCC exists to give compiler writers, ML frameworks, HPC engineers, and silicon designers a minimal, stable C ABI and plug-in discovery contract without hardcoding vendor identities or proprietary execution assumptions into core specifications.

Non-negotiable neutrality invariants:

1. **Zero Vendor Allow-Lists:** The reference loader and normative specification MUST NOT contain hardcoded vendor names, PCI IDs, or proprietary binary checks. All hardware targets integrate exclusively via declarative manifests and `occ_plugin_bind`.
2. **No Single-Entity Majority:** No single legal entity (including subsidiaries and controlled affiliates) may hold more than **33%** of voting seats on the Technical Steering Committee (TSC).
3. **Open Reference Implementation:** Every mandatory core feature MUST be executable on the spec-only reference CPU plug-in (`ref_cpu`) and validated by open conformance tests prior to ratification.

## 2. Governance Bodies

### Technical Steering Committee (TSC)
- **Composition:** 5 to 15 elected seats representing runtime maintainers, compiler engineers, framework consumers, and hardware provider implementers.
- **Term:** 12 months, staggered elections.
- **Responsibilities:** Ratifying normative spec versions, approving RFC graduation (`EXP` -> `EXT` -> `CORE`), maintaining the `struct_type` extension registry, and overseeing conformance policy.

### Working Groups (WGs)
- **ABI & Loader WG:** Owns `include/occ/occ.h`, `occ_plugin.h`, and `schemas/provider-manifest.schema.json`.
- **IR & Lowering WG:** Owns `occ.ir.v1`, `occ.pir.v1`, MLIR/StableHLO dialect mappings, and `occ.spirv.v1` envelopes.
- **Extensions WG:** Reviews numbered RFCs (quantized math, async DMA, collectives, profiling).
- **Conformance WG:** Curates litmus tests and verifies third-party certification submissions.

## 3. Quorum & Voting Thresholds

| Decision Type | Quorum | Approval Threshold |
| --- | --- | --- |
| Editorial docs / bug fixes | 2 maintainers | Lazy consensus (72 hours) |
| Experimental RFC (`EXP`) | 1 WG chair + 2 reviewers | Simple majority |
| Optional Extension (`EXT`) | 60% of TSC | 2/3 supermajority |
| Core ABI / Spec Major Version | 75% of TSC | 3/4 supermajority + 30-day public review |
| Charter Amendment | 80% of TSC | 3/4 supermajority across ≥ 3 unaffiliated entities |

Votes are recorded publicly with named rationale. Ties fail to advance. Abstentions do not count toward the denominator once quorum is satisfied.

## 4. Intellectual Property & Patent Policy

- **Source & Docs License:** Apache License 2.0 (see `LICENSE`).
- **Specification License:** Community Specification / Apache-2.0 compatible royalty-free grant.
- **Reciprocal Patent Commitment:** Contributors grant a perpetual, worldwide, non-exclusive, royalty-free patent license covering claims necessarily infringed by implementing ratified OCC Core or Extension specifications. Patent litigation against a conformant implementer regarding an OCC implementation terminates the litigant's license grants under the standard Apache-2.0 defensive termination clause.
- **No Undisclosed Encumbrances:** Any contributor aware of essential patent claims affecting a submitted RFC MUST disclose them prior to entering `EXT` review.

## 5. Transparency & Conduct

All TSC agendas, RFC debates, ABI break discussions, and conformance results are archived publicly. Participants adhere to the Contributor Covenant Code of Conduct and prioritize reproducible engineering evidence over commercial advocacy.
