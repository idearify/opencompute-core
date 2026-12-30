# OpenCompute Core — Standards Adoption Roadmap & Plugfest Guide

Publishing a specification alone never wins an industry standard. OCC follows a four-stage **developer-to-industry adoption flywheel**: remove an acute pain point first, prove legal neutrality, and land inside existing workflows before asking teams to rewrite.

---

## 1. Four-Stage Sequencing

| Stage | Primary Audience | Proof Artifact in This Repo | Unlock Trigger |
| --- | --- | --- | --- |
| **1. Wedge** | Systems & compiler hackers | Working loader (`src/loader/`), `occ.ref_cpu` + `occ.portable_ir`, [multi_backend_bench.py](../examples/benchmarks/multi_backend_bench.py), [porting-diffs-and-overhead.md](guides/porting-diffs-and-overhead.md) | Reproducible demo running one codebase on 2+ backends |
| **2. Interop** | ML & data framework maintainers | Zero-rewrite adapters (`opencompute.vec_add/saxpy/fma`), zero-copy DLPack (`dlpack.py`), [Dockerfile.conformance](../Dockerfile.conformance), compiler passes (`ir.fuse_fma`, `ir.emit_mlir`) | Drop-in usage without forcing raw spec authoring |
| **3. Coalition** | 2–3 challenger silicon & HPC/research teams | [plugin_template](../src/plugins/plugin_template/), [conformance.yml](../.github/workflows/conformance.yml) CI badge, [GRADUATION-RECEIPTS.md](rfcs/GRADUATION-RECEIPTS.md), Provider Submission template | Independent external implementations passing CI |
| **4. Procurement** | Enterprise & cloud architects | [PATENT-GRANT.md](../PATENT-GRANT.md), [foundation-transition.md](../charter/foundation-transition.md), [SECURITY.md](../SECURITY.md), [generate_sbom.py](../tools/generate_sbom.py) (SPDX 2.3 + CycloneDX 1.5), [release-supply-chain.yml](../.github/workflows/release-supply-chain.yml) | Neutral governance + audited supply-chain hygiene |

---

## 2. Non-Incumbent Coalition Strategy

To solve the silicon chicken-and-egg problem, anchor on two coalitions that already feel acute pain:

1. **Challenger / Custom AI Silicon Teams:** Startups and ASIC teams shipping inference/training chips without a CUDA-sized software budget. Offer `plugin_template` + `OCC-Core-1.0` conformance badge so their hardware runs standard Python/DLPack/C++/Rust workloads immediately.
2. **University, Research & HPC Groups:** Compiler labs building MLIR, StableHLO, SPIR-V, or custom ISA research backends that need a minimal, stable runtime harness with deterministic CPU reference execution.

---

## 3. High-Leverage Upstream PR Targets

Instead of pitch decks, ship small, concrete integration hooks where engineers already live:
- **MLIR / IREE:** Emit and ingest `occ.stablehlo.v1` / `occ.ir.v1` via `occ_pipeline_add_pass`.
- **DLPack / Python Ecosystem:** Keep `opencompute.Buffer.__dlpack__` compliant with NumPy, PyTorch, and JAX array APIs.
- **Packaging Ecosystems:** Publish recipes for **Conan**, **vcpkg**, **PyPI** (`bindings/python`), and **crates.io** (`bindings/rust`).
- **Observability:** Standardize vendor-neutral trace/event JSON schemas built over `occ_event_elapsed_ms`.

---

## 4. Quarterly Plugfest & Interoperability Bake-Off Runbook

Every quarter, host a focused 1-day interoperability sprint across participating implementers:

1. **Frozen Payload Pack (T-7 days):** Publish a shared bundle containing `occ.ir.v1`, `occ.pir.v1`, and `occ.spirv.v1` test vectors plus numerical tolerance baselines (`<= 1e-5` FP32).
2. **Cross-Runner Execution (Day 1 AM):** Every team runs the unmodified `Dockerfile.conformance` image with their provider manifest mounted at `/manifests`.
3. **Ambiguity Triage (Day 1 PM):** Any divergence between two providers becomes a reproducible test case in `tests/conformance/` immediately—never a multi-week mailing-list debate.
4. **Receipts & Recap (T+3 days):** Publish conformance badges, performance/fallback diffs, and any updated `EXP → EXT` entries in [GRADUATION-RECEIPTS.md](rfcs/GRADUATION-RECEIPTS.md).
