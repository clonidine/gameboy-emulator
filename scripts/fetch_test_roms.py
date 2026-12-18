#!/usr/bin/env python3
"""Download public homebrew Game Boy test ROM suites into build/test_roms/ (gitignored)."""

import os
import sys
import urllib.request
import zipfile
from pathlib import Path

SUITE_URL = "https://github.com/c-sp/game-boy-test-roms/releases/download/v7.0/game-boy-test-roms-v7.0.zip"
ACID2_REF_URL = "https://raw.githubusercontent.com/mattcurrie/dmg-acid2/master/assets/dmg-acid2.png"

def main() -> int:
    repo_root = Path(__file__).resolve().parent.parent
    dest_dir = repo_root / "build" / "test_roms"
    dest_dir.mkdir(parents=True, exist_ok=True)
    zip_path = dest_dir / "game-boy-test-roms-v7.0.zip"

    if not zip_path.exists():
        print(f"Downloading {SUITE_URL} ...")
        urllib.request.urlretrieve(SUITE_URL, zip_path)
    else:
        print(f"Archive already present: {zip_path}")

    marker = dest_dir / ".extracted_v7.0"
    if not marker.exists():
        print(f"Extracting {zip_path} -> {dest_dir} ...")
        with zipfile.ZipFile(zip_path, "r") as zf:
            zf.extractall(dest_dir)
        marker.write_text("ok\n", encoding="utf-8")

    # Fetch dmg-acid2 reference image if not present
    ref_png = dest_dir / "dmg-acid2-ref.png"
    if not ref_png.exists():
        try:
            urllib.request.urlretrieve(ACID2_REF_URL, ref_png)
        except Exception as exc:
            print(f"Warning: could not fetch dmg-acid2 ref PNG: {exc}", file=sys.stderr)

    print("Test ROM suites ready in:", dest_dir)
    for child in sorted(dest_dir.iterdir()):
        if child.is_dir():
            print("  -", child.name)
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
