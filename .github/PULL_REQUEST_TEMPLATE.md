## Summary
<!-- What does this PR change and why? -->

## Type of Change
- [ ] Bug fix
- [ ] New feature / extension (`occ.exp.*` / `occ.ext.*` / `acquire_table`)
- [ ] Documentation / porting diff / RFC
- [ ] Conformance test or benchmark
- [ ] Language binding improvement

## OCC Standards Checklist
- [ ] Core C ABI stability in `include/occ/occ.h` is preserved (no breaking struct/signature edits).
- [ ] Zero hardcoded vendor names, PCI IDs, or proprietary checks added to `src/loader/`.
- [ ] Any provider manifest validates against `schemas/provider-manifest.schema.json`.
- [ ] `ctest` and `pytest` pass locally (or `python tools/conformance_badge.py` run output attached).
- [ ] Contributions comply with `LICENSE` (Apache-2.0) and `PATENT-GRANT.md`.
