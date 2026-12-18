# DMGCore — Implementation Status

*Last updated: 2026-12-18 (initial working baseline)*

## Status Legend
- **Implemented**: Code written and compiles cleanly with zero warnings (MSVC `/W4`, Clang `-Wall -Wextra -Wpedantic -Wshadow`).
- **Tested**: Verified by automated unit/integration tests and/or ASan+UBSan.
- **Validated**: Verified against external hardware test ROM suites (Blargg / Mooneye / dmg-acid2).

## Subsystem Status
| Subsystem | Implemented | Tested | Validated | Notes |
|---|---|---|---|---|
| Build System & CMake Presets | Yes | Yes | N/A | MSVC, Clang ASan/UBSan, MinGW-w64 FetchContent ready |
| CRC32 & Utility Primitives | Yes | Yes | N/A | |
| Cartridge Loader & MBC1/2/3/5 + RTC | Yes | Yes (ASan+UBSan) | Partial | Mooneye MBC1 13/13, MBC2 7/7, MBC5 8/8; MBC3 RTC unit-tested (external tester next) |
| MMU & OAM DMA | Yes | Yes (ASan+UBSan) | Partial | Blargg `mem_timing`/`mem_timing-2` PASS; `oam_dma_timing` & `oam_dma_restart` next |
| Timer, Serial, Joypad | Yes | Yes (ASan+UBSan) | Partial | Mooneye timer 12/13 (`rapid_toggle` next) |
| SM83 CPU (512 opcodes + HALT bug) | Yes | Yes (ASan+UBSan) | Partial | Blargg `cpu_instrs` 11/11, `instr_timing`, `halt_bug` PASS; 13 Mooneye timing tests next |
| PPU (Dot-accurate FIFO) | Yes | Yes (ASan+UBSan) | Partial | `dmg-acid2` **0/23040 pixel diffs**! Mooneye PPU timing refinement next |
| APU (CH1-CH4 + Mixer + HPF) | Yes | Yes (ASan+UBSan) | Yes | Blargg `dmg_sound` **12/12 PASS** |
| Save States (`DMGS`) | Yes | Yes (ASan+UBSan) | N/A | Bit-exact round-trip determinism verified |
| Headless Runner & Benchmarks | Yes | Yes | N/A | Supports serial, Blargg RAM, Mooneye, BMP dump, CRC32, RSS, MHz/FPS |
| SDL2 + Win32 GUI Frontend | Yes | Built (0 warnings) | Pending | Needs interactive smoke test + ZIP check |
| GitHub Actions CI | Pending | No | No | Next milestone |
| Portable ZIP Release | Pending | No | No | Next milestone |

## Latest Test Results (Baseline)
- Unit tests (`dmgcore_tests`): **22/22 PASS** (MSVC Release & Clang 23 ASan+UBSan)
- Blargg `cpu_instrs`: **PASS** (11/11)
- Blargg `instr_timing`: **PASS**
- Blargg `mem_timing`: **PASS**
- Blargg `mem_timing-2`: **3/3 PASS**
- Blargg `dmg_sound`: **12/12 PASS** (`03-trigger` verified at 2000 frames)
- Blargg `halt_bug`: **PASS** (verified screenshot `Passed`)
- Blargg `oam_bug`: **1/8 PASS** (`3-non_causes` pass; OAM bug timing needs full refinement)
- `dmg-acid2`: **PASS (0/23,040 pixel diffs)**
- Mooneye (DMG-applicable): **65/94 PASS**

## Known Issues / Next Accuracy Targets
1. Mooneye instruction/DMA timing group (13 tests: `add_sp_e_timing`, `ld_hl_sp_e_timing`, `call_*`, `jp_*`, `push_timing`, `ret_*`, `reti_timing`, `rst_timing`, plus `oam_dma_timing`, `oam_dma_restart`).
2. Mooneye `timer/rapid_toggle`.
3. Mooneye post-boot DMG register states (`boot_div-dmgABCmgb`, `boot_hwio-dmgABCmgb`, `boot_sclk_align-dmgABCmgb`).
4. Mooneye PPU dot-phase interrupt timing (10 tests: `hblank_ly_scx_timing-GS`, `intr_2_*`, `lcdon_*`, `stat_lyc_onoff`, `vblank_stat_intr-GS`).
5. Blargg `oam_bug` (7 remaining tests: DMG OAM corruption bug exact instruction/scanline timing).
6. External `mbc3-tester` and `rtc3test` validation.

## Latest Benchmarks & Memory Usage
- `cpu_instrs` (MSVC Release, headless): **971.44 FPS (68.25 MHz, 16.27x real-time)**, peak RSS **5,132 KB**, `sizeof(Gb) = 134,856 bytes`.
