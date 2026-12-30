# Neutral Foundation Transition Plan

OpenCompute Core (OCC) follows a pragmatic three-stage governance path: move fast as an open GitHub repository during early adoption, then transition stewardship into a neutral, multi-stakeholder foundation home once independent implementers arrive.

## Stage 1 — Founding Open Repository (Current)
- **Home:** Public GitHub repository under **Apache-2.0** + [PATENT-GRANT.md](../PATENT-GRANT.md).
- **Decisions:** Transparent PR review, public RFCs in [`docs/rfcs/`](../docs/rfcs/), automated conformance CI.
- **Trigger to Advance:** ≥ 2 independent external hardware/runtime implementations passing `OCC-Core-1.0` conformance in CI.

## Stage 2 — Multi-Stakeholder TSC (Coalition Stage)
- **Structure:** Elected Technical Steering Committee (5–15 seats) per [governance.md](governance.md).
- **Neutrality Cap:** **No single legal entity** (including subsidiaries) may hold more than **33%** of voting TSC seats.
- **Trademark Escrow:** The `"OCC-Conformant"` mark is used strictly under [conformance-policy.md](conformance-policy.md) and never weaponized against competing vendors.
- **Trigger to Advance:** ≥ 4 unaffiliated organizations deploying OCC in production or silicon bring-up, plus at least one enterprise procurement request requiring foundation stewardship.

## Stage 3 — Neutral Foundation Home & LTS Guarantees
- **Target Homes:** Evaluate transfer of repository, trademarks, and domain to an established vendor-neutral foundation (e.g., Linux Foundation, LF AI & Data, or Khronos-style consortium) with zero single-vendor veto.
- **LTS Policy:** Maintain each major ABI branch (`OCC-1.x`) with **24+ months** of security patches, CVE disclosures, SPDX/CycloneDX SBOMs, and signed releases.
- **Asset Transfer Checklist:**
  - [ ] Trademark & domain transfer agreement executed
  - [ ] CLA/DCO & Apache-2.0 provenance audit complete
  - [ ] Reproducible CI & conformance badge infrastructure migrated to neutral org
  - [ ] Charter ratification vote (≥ 3/4 TSC across ≥ 3 unaffiliated entities)
