# OpenCompute Core (OCC) — Patent Non-Assertion & Royalty-Free Grant

This document summarizes and reinforces the patent commitment governing **OpenCompute Core (OCC)** specifications, headers, reference runtimes, and conforming plug-in implementations.

## 1. Royalty-Free, Reciprocal Patent Promise

In addition to the copyright and patent licenses granted under the [Apache License, Version 2.0](LICENSE), Contributors to OpenCompute Core make the following **non-assertion commitment** to any implementer ("You"):

- **Scope:** Any claim of a patent owned or licensable by a Contributor that is **necessarily infringed** by implementing the mandatory **OCC Core** specification (currently `OCC-Core-1.0`, `include/occ/occ.h`, `include/occ/occ_plugin.h`, `schemas/provider-manifest.schema.json`) or a ratified **OCC Optional Extension Profile** (`occ.ext.*`).
- **Clean-Room & Independent Implementations:** This commitment applies equally to clean-room implementations, proprietary hardware drivers, open-source GPU/NPU/FPGA plug-ins, and language bindings that implement the published OCC interfaces—whether or not they reuse code from this repository.
- **No Royalties or Per-Unit Fees:** Covered implementations carry **zero royalties**, certification tolls, or per-device licensing fees.

## 2. Defensive Termination (Reciprocity)

This non-assertion commitment is **reciprocal** and mirrors Section 3 of the Apache License 2.0:

- If You (or any affiliate You control) initiate patent litigation alleging that any OCC Specification, Reference Implementation, or Conformant Plug-In infringes a patent on account of implementing OCC Core or a ratified OCC Extension, all patent licenses and non-assertion promises granted to You under this document terminate automatically as of the date that litigation is filed.

## 3. Essential Patent Disclosure for RFCs

Before any experimental RFC (`occ.exp.*`) may graduate to a ratified optional extension (`occ.ext.*`) or core capability (`occ.core.*`), participating contributors MUST disclose any known essential patent claims covering the proposal in the corresponding RFC pull request so the Technical Steering Committee (TSC) and community can evaluate royalty-free availability or design around encumbered mechanisms.

## 4. Non-Legal Notice

This summary does not modify or replace the operative terms of the [Apache License 2.0](LICENSE). Where any conflict exists between this summary and the Apache License 2.0, the Apache License 2.0 governs for contributed source code and documentation.
