#!/usr/bin/env python3
"""Generate SPDX 2.3 JSON, CycloneDX 1.5 JSON, and SHA256SUMS.txt for OCC artifacts.

Zero external dependencies (Python 3.9+ stdlib only).
"""

from __future__ import annotations

import argparse
import hashlib
import json
import uuid
from datetime import datetime, timezone
from pathlib import Path
from typing import Iterable


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def collect_artifacts(repo_root: Path, build_dir: Path | None) -> list[tuple[str, Path, str]]:
    items: list[tuple[str, Path, str]] = []

    def add_files(paths: Iterable[Path], category: str) -> None:
        for p in sorted(paths):
            if p.is_file():
                try:
                    rel = p.resolve().relative_to(repo_root.resolve()).as_posix()
                except ValueError:
                    rel = p.name
                items.append((rel, p, category))

    # Public headers, schemas & license
    add_files((repo_root / "include" / "occ").glob("*.h"), "header")
    add_files((repo_root / "schemas").glob("*.json"), "schema")
    if (repo_root / "LICENSE").is_file():
        add_files([repo_root / "LICENSE"], "license")

    # Built binaries & generated manifests
    if build_dir and build_dir.exists():
        bins = [
            p
            for p in build_dir.iterdir()
            if p.is_file() and p.suffix.lower() in {".dll", ".so", ".dylib", ".exe", ".lib", ".a"}
        ]
        add_files(bins, "binary")
        mdir = build_dir / "manifests"
        if mdir.is_dir():
            add_files(mdir.glob("*.json"), "manifest")

    return items


def build_spdx(version: str, timestamp: str, artifacts: list[tuple[str, Path, str]]) -> dict:
    doc_ns = f"https://opencompute-core.org/spdx/occ-{version}-{uuid.uuid4()}"
    packages = []
    files = []
    relationships = [
        {
            "spdxElementId": "SPDXRef-DOCUMENT",
            "relationshipType": "DESCRIBES",
            "relatedSpdxElement": "SPDXRef-Package-OCC",
        }
    ]

    packages.append({
        "SPDXID": "SPDXRef-Package-OCC",
        "name": "opencompute-core",
        "versionInfo": version,
        "downloadLocation": "https://github.com/opencompute-core/opencompute-core",
        "filesAnalyzed": True,
        "licenseConcluded": "Apache-2.0",
        "licenseDeclared": "Apache-2.0",
        "copyrightText": "Copyright 2026 OpenCompute Core Contributors",
    })

    for idx, (rel, path, _cat) in enumerate(artifacts, start=1):
        fid = f"SPDXRef-File-{idx}"
        digest = sha256_file(path)
        files.append({
            "fileName": rel,
            "SPDXID": fid,
            "checksums": [{"algorithm": "SHA256", "checksumValue": digest}],
            "licenseConcluded": "Apache-2.0",
            "copyrightText": "Copyright 2026 OpenCompute Core Contributors",
        })
        relationships.append({
            "spdxElementId": "SPDXRef-Package-OCC",
            "relationshipType": "CONTAINS",
            "relatedSpdxElement": fid,
        })

    return {
        "spdxVersion": "SPDX-2.3",
        "dataLicense": "CC0-1.0",
        "SPDXID": "SPDXRef-DOCUMENT",
        "name": f"opencompute-core-{version}",
        "documentNamespace": doc_ns,
        "creationInfo": {
            "created": timestamp,
            "creators": ["Tool: opencompute-core/tools/generate_sbom.py"],
        },
        "packages": packages,
        "files": files,
        "relationships": relationships,
    }


def build_cyclonedx(version: str, timestamp: str, artifacts: list[tuple[str, Path, str]]) -> dict:
    components = []
    for rel, path, cat in artifacts:
        digest = sha256_file(path)
        ctype = "library" if cat == "binary" else "file"
        components.append({
            "type": ctype,
            "name": rel,
            "version": version,
            "hashes": [{"alg": "SHA-256", "content": digest}],
            "licenses": [{"license": {"id": "Apache-2.0"}}],
        })

    return {
        "bomFormat": "CycloneDX",
        "specVersion": "1.5",
        "serialNumber": f"urn:uuid:{uuid.uuid4()}",
        "version": 1,
        "metadata": {
            "timestamp": timestamp,
            "tools": [
                {
                    "vendor": "OpenCompute Core",
                    "name": "generate_sbom.py",
                    "version": "1.0.0",
                }
            ],
            "component": {
                "type": "library",
                "name": "opencompute-core",
                "version": version,
                "licenses": [{"license": {"id": "Apache-2.0"}}],
            },
        },
        "components": components,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate SPDX 2.3, CycloneDX 1.5, and SHA256SUMS.txt.")
    parser.add_argument("--version", default="1.0.0", help="Release version string")
    parser.add_argument("--build-dir", type=Path, default=Path("build/bin/Release"), help="Built binaries directory")
    parser.add_argument("--output-dir", type=Path, default=Path("build/supply-chain"), help="Output directory")
    args = parser.parse_args()

    repo_root = Path(__file__).resolve().parents[1]
    build_dir = args.build_dir if args.build_dir.is_absolute() else (repo_root / args.build_dir)
    out_dir = args.output_dir if args.output_dir.is_absolute() else (repo_root / args.output_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    timestamp = datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    artifacts = collect_artifacts(repo_root, build_dir)

    spdx_path = out_dir / "sbom.spdx.json"
    cdx_path = out_dir / "sbom.cdx.json"
    sums_path = out_dir / "SHA256SUMS.txt"

    spdx_path.write_text(json.dumps(build_spdx(args.version, timestamp, artifacts), indent=2) + "\n", encoding="utf-8")
    cdx_path.write_text(json.dumps(build_cyclonedx(args.version, timestamp, artifacts), indent=2) + "\n", encoding="utf-8")

    lines = [f"{sha256_file(p)}  {rel}" for rel, p, _cat in artifacts]
    sums_path.write_text("\n".join(lines) + ("\n" if lines else ""), encoding="utf-8")

    print(f"Generated SBOMs & checksums for {len(artifacts)} artifact(s) in {out_dir}")
    print(f"  - {spdx_path}")
    print(f"  - {cdx_path}")
    print(f"  - {sums_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
