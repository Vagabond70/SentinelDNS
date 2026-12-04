#!/usr/bin/env python3
"""Verify cross-browser extension builds, MV3 manifests, CSP hygiene, and Python<->JS feature parity."""
from __future__ import annotations

import json
import pathlib
import re
import subprocess
import sys

EXT_ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(EXT_ROOT / "scripts"))
sys.path.insert(0, str(EXT_ROOT / "ml"))

import build as ext_build  # noqa: E402
import train_system1  # noqa: E402


def verify_manifest_files(dist_dir: pathlib.Path, target: str) -> None:
    manifest = json.loads((dist_dir / "manifest.json").read_text())
    assert manifest["manifest_version"] == 3

    if target == "chromium":
        assert "service_worker" in manifest["background"]
        assert "scripts" not in manifest["background"]
        assert "browser_specific_settings" not in manifest
    elif target == "firefox":
        assert "scripts" in manifest["background"]
        assert "service_worker" not in manifest["background"]
        assert manifest["browser_specific_settings"]["gecko"]["id"]

    # Every declared resource path must exist
    paths = [
        *manifest["icons"].values(),
        manifest["action"]["default_popup"],
        *manifest["action"]["default_icon"].values(),
        manifest["options_ui"]["page"],
    ]
    if "service_worker" in manifest["background"]:
        paths.append(manifest["background"]["service_worker"])
    if "scripts" in manifest["background"]:
        paths.extend(manifest["background"]["scripts"])
    for cs in manifest["content_scripts"]:
        paths.extend(cs.get("css", []))
        paths.extend(cs.get("js", []))
    for war in manifest["web_accessible_resources"]:
        for r in war["resources"]:
            if "*" not in r:
                paths.append(r)

    for rel in paths:
        assert (dist_dir / rel).is_file(), f"[{target}] missing manifest file: {rel}"

    # Strict MV3 CSP: no inline <script> blocks in HTML
    for html_path in dist_dir.rglob("*.html"):
        text = html_path.read_text()
        for match in re.finditer(r"<script\b([^>]*)>(.*?)</script>", text, re.DOTALL | re.IGNORECASE):
            attrs, body = match.groups()
            assert "src=" in attrs and not body.strip(), f"Inline script disallowed in {html_path}"


def verify_feature_parity() -> None:
    samples = [
        {
            "platform": "youtube",
            "title": "Building a DNS Filter in C++20!!",
            "author": "SystemsCraft",
            "snippet": "UDP sockets and TTL cache",
            "isShort": False,
        },
        {
            "platform": "instagram",
            "title": "GRWM party #viralreels",
            "author": "fashion.daily",
            "snippet": "Wait for it!!",
            "isReel": True,
        },
    ]

    js_script = (
        f"import {{ extractFeatures }} from '{(EXT_ROOT / 'src/classifier/features.js').as_uri()}';\n"
        "const samples = JSON.parse(process.argv[1]);\n"
        "console.log(JSON.stringify(samples.map(s => Array.from(extractFeatures(s).vec))));\n"
    )
    proc = subprocess.run(
        ["node", "--input-type=module", "-e", js_script, json.dumps(samples)],
        capture_output=True,
        text=True,
        check=True,
    )
    js_vecs = json.loads(proc.stdout)

    for sample, js_vec in zip(samples, js_vecs):
        py_vec = train_system1.extract_features(sample)
        assert len(js_vec) == len(py_vec)
        max_diff = max(abs(float(a) - float(b)) for a, b in zip(py_vec, js_vec))
        assert max_diff < 1e-5, f"Feature vector drift detected: max_diff={max_diff}"


def main() -> None:
    ext_build.ensure_icons()
    base = json.loads((EXT_ROOT / "manifest.json").read_text())
    for target in ("chromium", "firefox"):
        out_dir = ext_build.build_target(base, target, make_zip=False)
        verify_manifest_files(out_dir, target)
        print(f"ok   {target} manifest and assets verified")

    verify_feature_parity()
    print("ok   Python <-> JS System 1 feature parity verified")
    print("all extension build and parity checks passed")


if __name__ == "__main__":
    main()
