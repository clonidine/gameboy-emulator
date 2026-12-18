# DMGCore — Engineering Plan & Milestones

## Goal
Build a complete, accurate Nintendo Game Boy (DMG-01) emulator from scratch in strict C17 for Windows 11 x86-64 using SDL2 and CMake, validated against Blargg, Mooneye, and dmg-acid2 test suites, packaged as a standalone portable Release ZIP.

## Environment Discovery
- Host OS: Windows 11 x86-64 (Ryzen 7 5700X, 32 GB RAM)
- Toolchains: MSVC 14.51.36231 (VS 18 BuildTools), Windows SDK 10.0.26100.0, Clang 23.1.6 (with ASan + UBSan)
- Build System: CMake 4.4.4, Ninja 1.13.2
- Dependency Strategy: Official SDL2 2.32.10 VC/MinGW prebuilt archives fetched via CMake `FetchContent` with SHA256 verification (fallback to `find_package(SDL2)`).
- Repository: `git@github.com:clonidine/gameboy-emulator.git` (`master` branch)

## Milestones & Dependency Graph

```text
M0: Scaffold & Docs & Build System
 └─> M1: Core Foundation (crc32, types, cart loader, MBC1/2/3/5 + RTC)
      └─> M2: Bus & Peripherals (MMU, OAM DMA, timer, serial, joypad)
           └─> M3: CPU SM83 (all 512 opcodes, flags, interrupts, HALT bug)
                ├─> M4: PPU (dot-accurate FIFO, BG/WIN/OBJ, STAT IRQ)
                ├─> M5: APU (CH1-CH4, frame sequencer, mixer, HPF)
                └─> M6: Save States & Headless Runner & Benchmarks
                     └─> M7: SDL2 Frontend & Native Win32 GUI
                          └─> M8: Conformance Validation (Blargg, Mooneye, dmg-acid2, ASan/UBSan)
                               └─> M9: Release Packaging, GitHub Actions CI & Final Report
```

## Checklist
- [x] Inspect environment, compilers, SDKs, sanitizers, Git remote
- [ ] M0: Repository scaffolding, CMakeLists, presets, persistent docs
- [ ] M1: Cartridge header parser, MBC1 (incl. MBC1M), MBC2, MBC3 (+RTC), MBC5, atomic `.sav` persistence
- [ ] M2: MMU, memory map, unused bit masks, OAM DMA timing/bus conflict, Timer (falling edge + reload glitches), Serial, Joypad
- [ ] M3: SM83 CPU (256 base + 256 CB opcodes, exact M-cycle bus stepping, DAA, HALT bug, EI/DI delay, IE push bug)
- [ ] M4: PPU (dot-accurate pixel FIFO, SCX/SCY, WY latch, 10-sprite limit, OBJ priority, STAT IRQ blocking, LCDC off/on quirks, palettes)
- [ ] M5: APU (CH1 sweep/duty/env/len, CH2, CH3 wave RAM quirks, CH4 LFSR, DIV-APU frame sequencer, stereo mixer, HPF)
- [ ] M6: Versioned CRC32-checked save states (`DMGS`), headless CLI runner, benchmark mode
- [ ] M7: SDL2 desktop app (video, audio ring buffer, keyboard/gamepad, resize, integer scale, fullscreen, drag-and-drop), native Win32 menus/dialogs (Open ROM, Settings/Volume/Controls, Palettes, Save/Load slots, Recent ROMs), built-in splash screen, portable INI config
- [ ] M8: Comprehensive unit/integration tests, Clang ASan+UBSan pass, Blargg test suite, Mooneye test suite, dmg-acid2 validation, bug-fix iterations
- [ ] M9: Performance & memory benchmarks, portable ZIP build, clean-test of ZIP, GitHub Actions CI green, final engineering report

## Next Priority Tasks
1. Implement M1 & M2 & M3 core foundation so we can compile and run our first unit tests and commit cleanly.
2. Immediately wire up Blargg `cpu_instrs` via `dmgcore_headless` as soon as M3 completes to drive accuracy fixes early.
