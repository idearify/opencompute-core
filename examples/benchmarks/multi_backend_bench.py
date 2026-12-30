#!/usr/bin/env python3
"""Multi-backend benchmark & numerical parity demo (zero application code changes).

Executes the exact same `vec_add` and `fma` workloads across every OCC provider
discovered via `OCC_MANIFEST_DIRS` (`occ.ref_cpu`, `occ.portable_ir`, and any
third-party GPU/NPU/FPGA plug-in).
"""

from __future__ import annotations

import os
import sys
from pathlib import Path

import numpy as np

REPO_ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO_ROOT / "bindings" / "python"))

from opencompute import run_across_all_backends  # noqa: E402


def main() -> int:
    sizes = [1024, 16384, 65536]
    print("OpenCompute Core — Multi-Backend Parity & Latency Benchmark")
    print("=" * 78)
    print(f"OCC_MANIFEST_DIRS = {os.environ.get('OCC_MANIFEST_DIRS', '<default sibling/system>')}")
    print()

    all_ok = True
    for op_name in ("vec_add", "fma"):
        print(f"Operation: {op_name}")
        print(f"  {'Size':>8}  {'Provider ID':<20} {'Tag':<22} {'ms':>9}  {'Max Diff':>10}  {'Note'}")
        print("  " + "-" * 74)
        for n in sizes:
            a = np.linspace(0.0, 10.0, n, dtype=np.float32)
            b = np.linspace(1.0, 5.0, n, dtype=np.float32)
            if op_name == "vec_add":
                expected = a + b
                results = run_across_all_backends("vec_add", a, b)
            else:
                c = np.linspace(-2.0, 3.0, n, dtype=np.float32)
                expected = a * b + c
                results = run_across_all_backends("fma", a, b, c)

            for r in results:
                err_vs_np = float(np.max(np.abs(r.output - expected)))
                ok = err_vs_np <= 1e-5 and r.max_abs_diff <= 1e-5
                if not ok:
                    all_ok = False
                note = "OK (ref)" if r.device_index == 0 else ("OK (parity)" if ok else "DRIFT!")
                if "ref_cpu" in r.provider_id or "portable_ir" in r.provider_id:
                    note += " [CPU/IR]"
                print(
                    f"  {n:>8}  {r.provider_id:<20} {r.implementation_tag:<22} "
                    f"{r.elapsed_ms:>9.3f}  {err_vs_np:>10.2e}  {note}"
                )
        print()

    print("Summary:", "ALL BACKENDS MATCH WITHIN 1e-5" if all_ok else "PARITY FAILURE DETECTED")
    return 0 if all_ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
