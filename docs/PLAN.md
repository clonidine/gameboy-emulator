# DMGCore — Engineering Plan & Milestones

## Goal
Build a complete, accurate Nintendo Game Boy (DMG-01) emulator from scratch in strict C17 for Windows 11 x86-64 using SDL2 and CMake, validated against Blargg, Mooneye, and dmg-acid2 test suites, packaged as a standalone portable Release ZIP.

## Environment Discovery
- Host OS: Windows 11 x86-64 (Ryzen 7 5700X, 32 GB RAM)
- Toolchains: MSVC 14.51.36231 (VS 18 BuildTools), Windows SDK 10.0.26100.0, Clang 23.1.6 (with ASan + UBSan)
- Build System: CMake 4.4.4, Ninja 1.13.2
- Dependency Strategy: Official SDL2 2.32.10 VC/MinGW prebuilt archives fetched via CMake `FetchContent` with SHA256 verification (fallback to `find_package(SDL2)`).
- Repository: `https://github.com/clonidine/gameboy-emulator.git` (`master` branch)

## Checklist
- [x] Inspect environment, compilers, SDKs, sanitizers, Git remote
- [x] M0: Repository scaffolding, CMakeLists, presets, persistent docs
- [x] M1: Cartridge header parser, MBC1 (incl. MBC1M), MBC2, MBC3 (+RTC), MBC5, atomic `.sav` persistence
- [x] M2: MMU, memory map, unused bit masks, OAM DMA timing/bus conflict/restart, Timer, DIV-aligned Serial, Joypad
- [x] M3: SM83 CPU (256 base + 256 CB opcodes, exact M-cycle bus stepping, DAA, HALT bug, EI/DI delay, IE push bug)
- [x] M4: PPU (dot-accurate pixel FIFO, SCX/SCY, WY latch, 10-sprite limit, OBJ priority, STAT IRQ blocking, VBlank Mode 2 quirk, LCD-on line 0, palettes)
- [x] M5: APU (CH1 sweep/duty/env/len, CH2, CH3 wave RAM quirks, CH4 LFSR, DIV-APU frame sequencer, stereo mixer, HPF)
- [x] M6: Versioned CRC32-checked save states (`DMGS`), headless CLI runner, benchmark mode
- [x] M7: SDL2 desktop app (video, audio ring buffer, keyboard/gamepad, resize, integer scale, fullscreen, drag-and-drop), native Win32 menus/dialogs, built-in splash screen, portable INI config
- [x] M8: Comprehensive unit/integration tests, Clang ASan+UBSan pass, Blargg test suite (21/27 incl. `cpu_instrs`, `instr_timing`, `mem_timing`, `mem_timing-2`, `dmg_sound` 12/12, `halt_bug`), Mooneye (84/94), `dmg-acid2` (0/23,040 diffs), `mbc3-tester` (127/127 standard banks)
- [~] M9: Static CRT (`/MT`) rebuild, performance & memory benchmarks, portable ZIP build & clean-room smoke test, GitHub Actions CI, final engineering report

## Future Accuracy Backlog (Post-0.1.0)
1. Fix the remaining 10 Mooneye DMG edge cases (`rapid_toggle`, `boot_sclk_align`, 5× `intr_2_*`, 2× `lcdon_*`, `stat_lyc_onoff`).
2. Complete DMG OAM corruption bug modeling for Blargg `oam_bug` `2, 4, 5, 6, 7, 8`.
3. Add interactive/automated test coverage for `rtc3test` sub-second write cases and verify MinGW-w64 build in CI matrix.
4. Add Game Boy Color (CGB) mode only if scope expands beyond DMG-01.
