#!/usr/bin/env python3
"""Build cross-browser MV3 packages (Chromium and Firefox) from extension/.

Usage:
    python3 extension/scripts/build.py
    python3 extension/scripts/build.py --zip
"""
from __future__ import annotations

import argparse
import json
import pathlib
import shutil
import struct
import zipfile
import zlib

EXT_ROOT = pathlib.Path(__file__).resolve().parent.parent
DIST_ROOT = EXT_ROOT / "dist"
GECKO_ID = "sentineldns-filter@local.invalid"
GECKO_MIN_VERSION = "113.0"

INCLUDE_DIRS = ("assets", "src")


def _png_chunk(tag: bytes, payload: bytes) -> bytes:
    crc = zlib.crc32(tag + payload) & 0xFFFFFFFF
    return struct.pack(">I", len(payload)) + tag + payload + struct.pack(">I", crc)


def render_shield_png(size: int) -> bytes:
    """Render a crisp anti-aliased shield + filter-bar PNG using stdlib only."""
    rows = []
    cx = (size - 1) / 2.0
    cy = (size - 1) / 2.0
    scale = size / 32.0

    for y in range(size):
        row = bytearray([0])  # filter type 0
        ny = (y - cy) / scale
        for x in range(size):
            nx = (x - cx) / scale
            # Shield silhouette in normalized [-16, 16] space
            in_shield = False
            if -12.5 <= ny <= 12.5:
                if ny < 2.0:
                    half_w = 10.5
                else:
                    t = (ny - 2.0) / 10.5
                    half_w = 10.5 * (1.0 - t * t)
                if abs(nx) <= half_w:
                    in_shield = True

            if not in_shield:
                row.extend((0, 0, 0, 0))
                continue

            # Inner border & filter bars
            border = (abs(nx) >= (10.5 - 1.5 if ny < 2.0 else max(0.0, 10.5 * (1.0 - ((ny - 2.0) / 10.5) ** 2) - 1.5))) or ny <= -11.0
            bar1 = -5.5 <= ny <= -3.3 and abs(nx) <= 6.2
            bar2 = -1.1 <= ny <= 1.1 and abs(nx) <= 4.3
            bar3 = 3.3 <= ny <= 5.5 and abs(nx) <= 2.3

            if border:
                row.extend((56, 189, 248, 255))  # sky-400 border
            elif bar1 or bar2 or bar3:
                row.extend((248, 250, 252, 255))  # crisp filter funnel bars
            else:
                row.extend((15, 23, 42, 255))  # slate-900 fill
        rows.append(bytes(row))

    ihdr = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    idat = zlib.compress(b"".join(rows), level=9)
    return b"\x89PNG\r\n\x1a\n" + _png_chunk(b"IHDR", ihdr) + _png_chunk(b"IDAT", idat) + _png_chunk(b"IEND", b"")


def ensure_icons() -> None:
    icons_dir = EXT_ROOT / "assets" / "icons"
    icons_dir.mkdir(parents=True, exist_ok=True)
    for size in (16, 48, 128):
        (icons_dir / f"icon{size}.png").write_bytes(render_shield_png(size))


def transform_manifest(base: dict, target: str) -> dict:
    manifest = json.loads(json.dumps(base))
    if target == "chromium":
        manifest["background"] = {
            "service_worker": "src/background.js",
            "type": "module",
        }
    elif target == "firefox":
        manifest["background"] = {
            "scripts": ["src/background.js"],
            "type": "module",
        }
        manifest["browser_specific_settings"] = {
            "gecko": {
                "id": GECKO_ID,
                "strict_min_version": GECKO_MIN_VERSION,
                "data_collection_permissions": {
                    "required": ["none"],
                },
            }
        }
    else:
        raise ValueError(f"Unknown build target: {target}")
    return manifest


def build_target(base_manifest: dict, target: str, make_zip: bool) -> pathlib.Path:
    out_dir = DIST_ROOT / target
    if out_dir.exists():
        shutil.rmtree(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    for folder in INCLUDE_DIRS:
        src_dir = EXT_ROOT / folder
        if src_dir.exists():
            shutil.copytree(src_dir, out_dir / folder)

    manifest = transform_manifest(base_manifest, target)
    (out_dir / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")

    if make_zip:
        archive_ext = "xpi" if target == "firefox" else "zip"
        archive_path = DIST_ROOT / f"sentineldns-filter-{target}.{archive_ext}"
        with zipfile.ZipFile(archive_path, "w", compression=zipfile.ZIP_DEFLATED) as zf:
            for file_path in sorted(out_dir.rglob("*")):
                if file_path.is_file():
                    zf.write(file_path, file_path.relative_to(out_dir))
    return out_dir


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--zip", action="store_true", help="Also write .zip/.xpi archives in extension/dist/")
    args = parser.parse_args()

    ensure_icons()
    base_manifest = json.loads((EXT_ROOT / "manifest.json").read_text())
    for target in ("chromium", "firefox"):
        out = build_target(base_manifest, target, make_zip=args.zip)
        print(f"built {target}: {out}")


if __name__ == "__main__":
    main()
