#!/usr/bin/env python3
"""Assemble a self-contained portable Windows x64 ZIP package for DMGCore."""

import argparse
import shutil
import sys
import zipfile
from pathlib import Path

VERSION = "0.1.0"

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--build-dir", default="build/msvc-release")
    parser.add_argument("--out-dir", default="dist")
    args = parser.parse_args()

    repo_root = Path(__file__).resolve().parent.parent
    build_dir = (repo_root / args.build_dir).resolve()
    out_dir = (repo_root / args.out_dir).resolve()
    stage_dir = out_dir / f"dmgcore-{VERSION}-win64-portable"
    zip_path = out_dir / f"dmgcore-{VERSION}-win64-portable.zip"

    required_files = [
        (build_dir / "dmgcore.exe", "dmgcore.exe"),
        (build_dir / "SDL2.dll", "SDL2.dll"),
        (build_dir / "dmgcore_headless.exe", "dmgcore_headless.exe"),
        (repo_root / "README.md", "README.md"),
        (repo_root / "LICENSE", "LICENSE"),
        (repo_root / "THIRD_PARTY_NOTICES.md", "THIRD_PARTY_NOTICES.md"),
    ]

    for src, _ in required_files:
        if not src.exists():
            print(f"Missing required file: {src}", file=sys.stderr)
            return 1

    if stage_dir.exists():
        shutil.rmtree(stage_dir)
    stage_dir.mkdir(parents=True, exist_ok=True)
    (stage_dir / "saves").mkdir(exist_ok=True)

    for src, rel in required_files:
        shutil.copy2(src, stage_dir / rel)

    if zip_path.exists():
        zip_path.unlink()

    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        for item in sorted(stage_dir.rglob("*")):
            arcname = f"{stage_dir.name}/{item.relative_to(stage_dir).as_posix()}"
            if item.is_dir():
                zf.writestr(arcname + "/", b"")
            else:
                zf.write(item, arcname)

    size_mb = zip_path.stat().st_size / (1024 * 1024)
    print(f"Packaged {zip_path} ({size_mb:.2f} MiB)")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
