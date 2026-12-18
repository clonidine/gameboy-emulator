# DMGCore

A Nintendo Game Boy (**DMG-01**) emulator written from scratch in strict **C17** for Windows 11 x86-64, using **SDL2** for video, audio, and controller input, and **CMake** as the build system.

<p align="center">
  <img src="docs/screenshots/launcher.png" alt="DMGCore Start Screen showing Tobu Tobu Girl cover" width="420" />
  &nbsp;&nbsp;
  <img src="docs/screenshots/dmg-acid2.png" alt="dmg-acid2 pixel-exact output" width="210" />
</p>
<p align="center">
  <sub>Interactive 320×288 launcher with <a href="https://tangramgames.dk/tobutobugirl/">Tobu Tobu Girl</a> (MIT homebrew) &amp; pixel-exact <code>dmg-acid2</code> (0 / 23,040 diffs).</sub>
</p>

## Features
- **Pure C17 core (`dmgcore`)** with manual memory management and zero external dependencies.
- **CPU SM83**: all 256 base opcodes + 256 `CB` opcodes, exact flag/DAA/`ADD SP,e` behavior, M-cycle bus-accurate stepping, `EI`/`DI` delay, `HALT` bug, `IE`-push interrupt cancellation, and `STOP`/illegal-opcode handling.
- **MMU & Peripherals**: full DMG memory map, Echo RAM, VRAM/OAM access lockouts, unused I/O bit masks, OAM DMA (1 M-cycle startup delay + 160-cycle lock + restart support), falling-edge Timer with overflow/reload glitches, DIV-aligned Serial, and Joypad matrix with falling-edge IRQ.
- **PPU**: dot-accurate pixel FIFO renderer (BG/Window/Sprites, `SCX % 8` fine scroll discard, `WY` latch & internal window counter, 10-sprite/line limit, DMG X/OAM-index priority, 8x8/8x16 sprites, STAT IRQ blocking, line 153 quirk, LCD-on first-line timing). Verified **0 / 23,040 pixel diffs** on `dmg-acid2`.
- **APU**: all 4 DMG channels (CH1 pulse+sweep, CH2 pulse, CH3 programmable wave with DMG quirks, CH4 LFSR noise), 512 Hz DIV-driven frame sequencer, stereo panning, DC-blocking high-pass filter, 48 kHz SDL2 float output. Verified **12 / 12 PASS** on Blargg `dmg_sound`.
- **Cartridge Mappers & Persistence**: ROM ONLY, MBC1 (including Mode 0/1 & MBC1M multicarts), MBC2 (512×4-bit RAM), MBC3 (+ Real-Time Clock with latch, halt/carry flags & Unix-timestamp persistence), MBC5 (9-bit ROM bank incl. bank 0 & rumble flag). Atomic `.sav` battery saves.
- **Save States**: versioned little-endian `"DMGS"` format with ROM CRC32 validation and payload CRC32 integrity checks (slots `0–9`).
- **Desktop GUI (`dmgcore.exe`)**:
  - Native Windows menu bar and `GetOpenFileNameW` ROM/Boot ROM pickers.
  - Drag-and-drop `.gb` loading and interactive **Start Screen / Launcher** (`320×288` pixel-art UI) with recent ROM list, auto-captured palette-adaptive covers (`.cvr` / custom `.bmp`), ROM metadata & save badges, live 4-channel VU visualizer, and an original C17 chiptune soundtrack + UI SFX.
  - Resizable window (10:9 aspect ratio, optional integer scaling) and fullscreen (`F11` / `Alt+Enter`).
  - 6 built-in DMG palettes, master volume slider, mute, and per-channel toggles (CH1–CH4).
  - Keyboard and SDL2 GameController hotplugging with interactive remapping dialog.
  - Portable `dmgcore.ini` config and `saves/` folder right beside the executable.
- **Headless Runner & Benchmarks (`dmgcore_headless.exe`)**: zero-SDL2 CLI supporting Blargg serial & RAM protocols, Mooneye breakpoint detection, 24-bit BMP screenshots, framebuffer CRC32, FPS/MHz/RSS benchmarking.

## Quick Start (Portable ZIP)
1. Extract `dmgcore-0.1.0-win64-portable.zip` to any folder.
2. Run `dmgcore.exe` (no installation or dev tools required).
3. Press `Ctrl+O` (or drag & drop a `.gb` ROM file onto the window) and play.

## Controls & Hotkeys
| Game Boy | Default Keyboard | Default Gamepad |
|---|---|---|
| D-Pad | Arrow Keys | D-Pad / Left Stick |
| A | `X` | East Button (B on Xbox layout) |
| B | `Z` | South Button (A on Xbox layout) |
| Select | `Right Shift` | Back / View |
| Start | `Enter` | Start / Menu |

All bindings can be changed in **Input → Controls & Audio Settings...** (`Ctrl+,`).

| Hotkey | Action |
|---|---|
| `Ctrl+O` | Open ROM |
| `Ctrl+P` | Pause / Resume |
| `Ctrl+R` | Reset |
| `Tab` | Toggle Fast Forward |
| `F5` / `F9` | Quick Save / Load State (active slot) |
| `F12` | Save ROM cover screenshot (`.cvr`) for Start Screen |
| `0–9` | Select Save State Slot |
| `M` / `+` / `-` | Mute / Volume Up / Volume Down |
| `F11` / `Alt+Enter` | Toggle Fullscreen |
| `Ctrl+,` | Audio, Display & Controls Settings |

Start Screen shortcuts: `Up`/`Down` or mouse wheel (select), `Enter` / double-click (play), `O` (open ROM), `Del` (remove from recents), `P` (cycle DMG palette), `M` (toggle launcher music). Custom 24/32-bit uncompressed covers can also be placed at `saves/covers/<rom-stem>.bmp`.

## Building from Source (Windows)

### Prerequisites
- CMake >= 3.24 and Ninja
- Visual Studio Build Tools (MSVC) or LLVM Clang or MinGW-w64
- Internet access on first configure (CMake automatically fetches SHA256-pinned official SDL2 2.32.10 VC/MinGW archive via `FetchContent`), or pass `-DSDL2_DIR=...`.

### MSVC + Ninja (Release)
```powershell
# From a Developer Command Prompt (or after running vcvars64.bat)
cmake --preset msvc-release
cmake --build --preset msvc-release
ctest --preset msvc-release
```

### Clang with ASan + UBSan (Core + Headless + Unit Tests)
```powershell
cmake --preset clang-sanitizers
cmake --build --preset clang-sanitizers
ctest --preset clang-sanitizers
```

### MinGW-w64 + Ninja
```powershell
cmake -S . -B build/mingw-release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/mingw-release
ctest --test-dir build/mingw-release --output-on-failure
```

### Headless Testing & Benchmarks
```powershell
# Fetch public homebrew test ROM suites into gitignored build/test_roms/
python scripts/fetch_test_roms.py

# Run Blargg, Mooneye, and dmg-acid2 suites
python scripts/run_rom_suite.py --exe build/msvc-release/dmgcore_headless.exe --suite all

# Benchmark a ROM
.\build\msvc-release\dmgcore_headless.exe --rom path\to\rom.gb --frames 1200 --bench
```

### Package Portable ZIP
```powershell
python scripts/package_release.py --build-dir build/msvc-release
```

## Documentation
- [Architecture](docs/ARCHITECTURE.md)
- [Engineering Plan & Milestones](docs/PLAN.md)
- [Implementation Status & Benchmarks](docs/STATUS.md)
- [Testing & Conformance Results](docs/TESTING.md)
- [Third-Party Notices](THIRD_PARTY_NOTICES.md)

## Legal
DMGCore contains no copyrighted Nintendo ROMs, boot ROMs, or third-party emulator source code. Only supply ROMs you are legally entitled to use.
Licensed under the [MIT License](LICENSE). SDL2 is licensed under the zlib license.
