#!/usr/bin/env python3
"""Run Blargg, Mooneye, and dmg-acid2 test suites against dmgcore_headless."""

import argparse
import os
import subprocess
import sys
from pathlib import Path

def run_test(exe: Path, rom: Path, extra_args: list[str], timeout_s: int = 30) -> tuple[int, str]:
    cmd = [str(exe), "--rom", str(rom), *extra_args]
    try:
        proc = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout_s, errors="replace")
        return proc.returncode, (proc.stdout + proc.stderr).strip()
    except subprocess.TimeoutExpired:
        return 124, "TIMEOUT"

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--exe", default="build/core-msvc/dmgcore_headless.exe")
    parser.add_argument("--suite", choices=["all", "blargg", "mooneye", "acid2"], default="all")
    args = parser.parse_args()

    repo_root = Path(__file__).resolve().parent.parent
    exe = (repo_root / args.exe).resolve()
    roms_root = repo_root / "build" / "test_roms"
    if not exe.exists():
        print(f"Executable not found: {exe}", file=sys.stderr)
        return 2
    if not roms_root.exists():
        print(f"Test ROMs not found in {roms_root}. Run scripts/fetch_test_roms.py first.", file=sys.stderr)
        return 2

    failures = 0

    if args.suite in ("all", "blargg"):
        print("\n=== BLARGG TEST SUITES ===")
        blargg_roms = [
            ("cpu_instrs", "blargg/cpu_instrs/cpu_instrs.gb", 4000, "serial"),
            ("instr_timing", "blargg/instr_timing/instr_timing.gb", 1000, "serial"),
            ("mem_timing", "blargg/mem_timing/mem_timing.gb", 1000, "serial"),
            ("mem_timing-2/01-read_timing", "blargg/mem_timing-2/rom_singles/01-read_timing.gb", 600, "ram"),
            ("mem_timing-2/02-write_timing", "blargg/mem_timing-2/rom_singles/02-write_timing.gb", 600, "ram"),
            ("mem_timing-2/03-modify_timing", "blargg/mem_timing-2/rom_singles/03-modify_timing.gb", 600, "ram"),
            ("dmg_sound/01-registers", "blargg/dmg_sound/rom_singles/01-registers.gb", 600, "ram"),
            ("dmg_sound/02-len ctr", "blargg/dmg_sound/rom_singles/02-len ctr.gb", 600, "ram"),
            ("dmg_sound/03-trigger", "blargg/dmg_sound/rom_singles/03-trigger.gb", 2000, "ram"),
            ("dmg_sound/04-sweep", "blargg/dmg_sound/rom_singles/04-sweep.gb", 600, "ram"),
            ("dmg_sound/05-sweep details", "blargg/dmg_sound/rom_singles/05-sweep details.gb", 600, "ram"),
            ("dmg_sound/06-overflow on trigger", "blargg/dmg_sound/rom_singles/06-overflow on trigger.gb", 600, "ram"),
            ("dmg_sound/07-len sweep period sync", "blargg/dmg_sound/rom_singles/07-len sweep period sync.gb", 600, "ram"),
            ("dmg_sound/08-len ctr during power", "blargg/dmg_sound/rom_singles/08-len ctr during power.gb", 600, "ram"),
            ("dmg_sound/09-wave read while on", "blargg/dmg_sound/rom_singles/09-wave read while on.gb", 600, "ram"),
            ("dmg_sound/10-wave trigger while on", "blargg/dmg_sound/rom_singles/10-wave trigger while on.gb", 600, "ram"),
            ("dmg_sound/11-regs after power", "blargg/dmg_sound/rom_singles/11-regs after power.gb", 600, "ram"),
            ("dmg_sound/12-wave write while on", "blargg/dmg_sound/rom_singles/12-wave write while on.gb", 600, "ram"),
            ("oam_bug/1-lcd_sync", "blargg/oam_bug/rom_singles/1-lcd_sync.gb", 600, "ram"),
            ("oam_bug/2-causes", "blargg/oam_bug/rom_singles/2-causes.gb", 600, "ram"),
            ("oam_bug/3-non_causes", "blargg/oam_bug/rom_singles/3-non_causes.gb", 600, "ram"),
            ("oam_bug/4-scanline_timing", "blargg/oam_bug/rom_singles/4-scanline_timing.gb", 600, "ram"),
            ("oam_bug/5-timing_bug", "blargg/oam_bug/rom_singles/5-timing_bug.gb", 600, "ram"),
            ("oam_bug/6-timing_no_bug", "blargg/oam_bug/rom_singles/6-timing_no_bug.gb", 600, "ram"),
            ("oam_bug/7-timing_effect", "blargg/oam_bug/rom_singles/7-timing_effect.gb", 600, "ram"),
            ("oam_bug/8-instr_effect", "blargg/oam_bug/rom_singles/8-instr_effect.gb", 600, "ram"),
            ("halt_bug", "blargg/halt_bug.gb", 600, "screen"),
        ]
        b_pass = 0
        for name, rel, frames, mode in blargg_roms:
            rom = roms_root / rel
            if not rom.exists():
                print(f"  SKIP {name} (missing)")
                continue
            extra = ["--frames", str(frames)]
            if mode == "serial":
                extra += ["--serial", "--stop-on-serial"]
            elif mode == "ram":
                extra += ["--blargg-ram"]
            else:
                out_bmp = repo_root / "build" / f"{name}.bmp"
                extra += ["--screenshot", str(out_bmp), "--crc"]
            rc, out = run_test(exe, rom, extra)
            summary = " | ".join(line.strip() for line in out.splitlines() if line.strip())
            if mode == "screen":
                print(f"  INFO {name} (rc={rc}): {summary[:140]}")
            elif rc == 0 and "Passed" in out:
                b_pass += 1
                print(f"  PASS {name}")
            else:
                failures += 1
                print(f"  FAIL {name} (rc={rc}): {summary[:140]}")
        print(f"Blargg summary: {b_pass}/{len(blargg_roms) - 1} serial/ram passed (+halt_bug screenshot)")

    if args.suite in ("all", "mooneye"):
        print("\n=== MOONEYE TEST SUITE (DMG-applicable) ===")
        mts_root = roms_root / "mooneye-test-suite"
        selected = []
        for sub in ("acceptance", "emulator-only"):
            sub_dir = mts_root / sub
            if not sub_dir.exists():
                continue
            for rom in sorted(sub_dir.rglob("*.gb")):
                name = rom.stem
                # Skip CGB/SGB/MGB/DMG0-only hardware variants; keep generic and DMG-ABC tests
                if any(tag in name for tag in ("-C", "-S", "-mgb", "-sgb", "-A", "-dmg0", "-dmgB", "GS_")):
                    continue
                if name.endswith("-dmgAB") or name.endswith("sgb2"):
                    continue
                selected.append(rom)

        m_pass = 0
        m_fail = 0
        m_timeout = 0
        for rom in selected:
            rel = rom.relative_to(mts_root).as_posix()
            rc, out = run_test(exe, rom, ["--frames", "400", "--mooneye"])
            if rc == 0 and "MOONEYE=PASS" in out:
                m_pass += 1
                print(f"  PASS {rel}")
            elif rc == 1:
                m_fail += 1
                failures += 1
                print(f"  FAIL {rel}")
            else:
                m_timeout += 1
                failures += 1
                print(f"  TIME {rel}")
        print(f"Mooneye summary: {m_pass} pass, {m_fail} fail, {m_timeout} timeout (total {len(selected)})")

    if args.suite in ("all", "acid2"):
        print("\n=== DMG-ACID2 ===")
        acid_rom = roms_root / "dmg-acid2" / "dmg-acid2.gb"
        ref_png = roms_root / "dmg-acid2" / "dmg-acid2-dmg.png"
        out_bmp = repo_root / "build" / "dmg-acid2-mono.bmp"
        if acid_rom.exists():
            rc, out = run_test(exe, acid_rom, ["--frames", "60", "--palette", "5",
                                               "--screenshot", str(out_bmp), "--crc"])
            print(f"  dmg-acid2 rc={rc} {out} -> {out_bmp}")
            if rc == 0 and ref_png.exists() and out_bmp.exists():
                diffs = compare_bmp_to_gray2_png(out_bmp, ref_png)
                if diffs == 0:
                    print("  PASS dmg-acid2 (0/23040 pixel diffs)")
                else:
                    failures += 1
                    print(f"  FAIL dmg-acid2 ({diffs}/23040 pixel diffs)")
        else:
            print("  SKIP dmg-acid2 (missing)")

    return 0 if failures == 0 else 1

def compare_bmp_to_gray2_png(bmp_path: Path, png_path: Path) -> int:
    import struct
    import zlib

    bd = bmp_path.read_bytes()
    w, h = struct.unpack("<ii", bd[18:26])
    off = struct.unpack("<I", bd[10:14])[0]
    stride = ((w * 3 + 3) // 4) * 4
    bmp = []
    for y in range(h - 1, -1, -1):
        row = bd[off + y * stride : off + y * stride + w * 3]
        bmp.append([(row[x * 3] + row[x * 3 + 1] + row[x * 3 + 2]) // 3 for x in range(w)])

    pd = png_path.read_bytes()
    i = 8
    idat = b""
    pw = ph = 0
    while i < len(pd):
        ln, tp = struct.unpack(">I4s", pd[i : i + 8])
        data = pd[i + 8 : i + 8 + ln]
        i += 12 + ln
        if tp == b"IHDR":
            pw, ph = struct.unpack(">II", data[:8])
        elif tp == b"IDAT":
            idat += data
        elif tp == b"IEND":
            break
    raw = zlib.decompress(idat)
    rb = (pw * 2 + 7) // 8
    rows = []
    pos = 0
    for _ in range(ph):
        flt = raw[pos]
        pos += 1
        row = bytearray(raw[pos : pos + rb])
        pos += rb
        if flt == 1:
            for x in range(1, len(row)):
                row[x] = (row[x] + row[x - 1]) & 255
        elif flt == 2:
            for x in range(len(row)):
                row[x] = (row[x] + rows[-1][x]) & 255
        elif flt == 3:
            for x in range(len(row)):
                a = row[x - 1] if x >= 1 else 0
                b = rows[-1][x] if rows else 0
                row[x] = (row[x] + ((a + b) >> 1)) & 255
        elif flt == 4:
            for x in range(len(row)):
                a = row[x - 1] if x >= 1 else 0
                b = rows[-1][x] if rows else 0
                c = rows[-1][x - 1] if (rows and x >= 1) else 0
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                row[x] = (row[x] + pr) & 255
        rows.append(row)
    shades = {0: 0x00, 1: 0x55, 2: 0xAA, 3: 0xFF}
    png = [[shades[(rows[y][x // 4] >> ((3 - (x % 4)) * 2)) & 3] for x in range(pw)] for y in range(ph)]
    return sum(1 for y in range(h) for x in range(w) if bmp[y][x] != png[y][x])

if __name__ == "__main__":
    raise SystemExit(main())
