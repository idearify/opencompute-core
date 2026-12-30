#!/usr/bin/env python3
"""Run OCC conformance suites and emit machine-readable report + CI badge (JSON & SVG)."""

from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path


def find_runtime_artifacts(build_dir: Path, config: str | None) -> tuple[Path, Path]:
    candidates = []
    if config:
        candidates.append(build_dir / "bin" / config)
    candidates.append(build_dir / "bin")
    lib_name = "occ.dll" if sys.platform == "win32" else ("libocc.dylib" if sys.platform == "darwin" else "libocc.so")
    for c in candidates:
        lib = c / lib_name
        mdir = c / "manifests"
        if lib.exists():
            return lib, mdir
    raise FileNotFoundError(f"Could not find {lib_name} under {build_dir}")


def render_svg_badge(label: str, message: str, color_hex: str) -> str:
    lw = max(84, len(label) * 7 + 18)
    mw = max(72, len(message) * 6 + 20)
    total = lw + mw
    return f"""<svg xmlns="http://www.w3.org/2000/svg" width="{total}" height="22" role="img" aria-label="{label}: {message}">
  <linearGradient id="s" x2="0" y2="100%">
    <stop offset="0" stop-color="#fff" stop-opacity=".08"/>
    <stop offset="1" stop-opacity=".12"/>
  </linearGradient>
  <clipPath id="r"><rect width="{total}" height="22" rx="4" fill="#fff"/></clipPath>
  <g clip-path="url(#r)">
    <rect width="{lw}" height="22" fill="#111820"/>
    <rect x="{lw}" width="{mw}" height="22" fill="#{color_hex}"/>
    <rect width="{total}" height="22" fill="url(#s)"/>
  </g>
  <g fill="#fff" text-anchor="middle" font-family="Verdana,Geneva,DejaVu Sans,sans-serif" font-size="11" font-weight="600">
    <text x="{lw / 2}" y="15">{label}</text>
    <text x="{lw + mw / 2}" y="15" fill="#071008">{message}</text>
  </g>
</svg>
"""


def main() -> int:
    parser = argparse.ArgumentParser(description="Run OCC conformance tests and emit CI report/badge.")
    parser.add_argument("--build-dir", type=Path, default=Path("build"))
    parser.add_argument("--config", default=None, help="Multi-config CMake build config (e.g., Release)")
    parser.add_argument("--output-dir", type=Path, default=Path("build/conformance-artifacts"))
    parser.add_argument("--manifest-dir", type=Path, default=None, help="Override OCC_MANIFEST_DIRS")
    args = parser.parse_args()

    repo_root = Path(__file__).resolve().parents[1]
    build_dir = args.build_dir if args.build_dir.is_absolute() else (repo_root / args.build_dir)
    out_dir = args.output_dir if args.output_dir.is_absolute() else (repo_root / args.output_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    lib_path, default_manifest_dir = find_runtime_artifacts(build_dir, args.config)
    manifest_dir = args.manifest_dir.resolve() if args.manifest_dir else default_manifest_dir

    # 1. Run CTest
    ctest_cmd = ["ctest", "--test-dir", str(build_dir), "--output-on-failure"]
    if args.config:
        ctest_cmd.extend(["-C", args.config])
    ctest_res = subprocess.run(ctest_cmd, capture_output=True, text=True)
    ctest_ok = ctest_res.returncode == 0
    m_ctest = re.search(r"(\d+)\s+tests failed out of\s+(\d+)", ctest_res.stdout)
    ctest_total = int(m_ctest.group(2)) if m_ctest else 0
    ctest_failed = int(m_ctest.group(1)) if m_ctest else (0 if ctest_ok else 1)
    ctest_passed = max(ctest_total - ctest_failed, 0)

    # 2. Run Python pytest conformance suite
    env = os.environ.copy()
    env["OCC_LIB_PATH"] = str(lib_path)
    env["OCC_MANIFEST_DIRS"] = str(manifest_dir)
    env["PYTHONPATH"] = str(repo_root / "bindings" / "python")
    env["PYTEST_DISABLE_PLUGIN_AUTOLOAD"] = "1"
    pytest_cmd = [sys.executable, "-m", "pytest", str(repo_root / "tests" / "conformance" / "test_python_binding.py"), "-q"]
    pytest_res = subprocess.run(pytest_cmd, env=env, capture_output=True, text=True)
    pytest_ok = pytest_res.returncode == 0
    m_pass = re.search(r"(\d+)\s+passed", pytest_res.stdout)
    m_fail = re.search(r"(\d+)\s+failed", pytest_res.stdout)
    pytest_passed = int(m_pass.group(1)) if m_pass else 0
    pytest_failed = int(m_fail.group(1)) if m_fail else (0 if pytest_ok else 1)

    # 3. Query discovered providers via Python bindings
    providers = []
    try:
        sys.path.insert(0, str(repo_root / "bindings" / "python"))
        os.environ["OCC_LIB_PATH"] = str(lib_path)
        os.environ["OCC_MANIFEST_DIRS"] = str(manifest_dir)
        from opencompute import Runtime

        with Runtime() as rt:
            for i in range(rt.device_count):
                info = rt.device_info(i)
                providers.append({
                    "device_index": i,
                    "provider_id": info.provider_id,
                    "implementation_tag": info.implementation_tag,
                    "abi_version": info.abi_version,
                })
    except Exception as exc:  # pragma: no cover
        providers.append({"error": str(exc)})

    total_passed = ctest_passed + pytest_passed
    total_tests = total_passed + ctest_failed + pytest_failed
    all_ok = ctest_ok and pytest_ok and total_tests > 0

    report = {
        "schema_version": "1.0.0",
        "profile": "OCC-Core-1.0",
        "timestamp": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "platform": sys.platform,
        "status": "PASS" if all_ok else "FAIL",
        "numerical_tolerance_f32": 1e-5,
        "ctest": {"passed": ctest_passed, "failed": ctest_failed, "ok": ctest_ok},
        "pytest": {"passed": pytest_passed, "failed": pytest_failed, "ok": pytest_ok},
        "total": {"passed": total_passed, "tests": total_tests},
        "providers": providers,
    }

    label = "OCC-Conformant 1.0"
    message = f"passing ({total_passed}/{total_tests})" if all_ok else f"failing ({total_passed}/{total_tests})"
    color = "76e000" if all_ok else "f43f5e"

    badge_json = {
        "schemaVersion": 1,
        "label": label,
        "message": message,
        "color": color,
    }

    (out_dir / "conformance-report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    (out_dir / "conformance-badge.json").write_text(json.dumps(badge_json, indent=2) + "\n", encoding="utf-8")
    (out_dir / "conformance-badge.svg").write_text(render_svg_badge(label, message, color), encoding="utf-8")

    print(f"Conformance status: {report['status']} ({total_passed}/{total_tests}) -> {out_dir}")
    if not ctest_ok:
        print(ctest_res.stdout)
        print(ctest_res.stderr)
    if not pytest_ok:
        print(pytest_res.stdout)
        print(pytest_res.stderr)
    return 0 if all_ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
