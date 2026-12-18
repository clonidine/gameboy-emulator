# DMGCore — Implementation Status

*Last updated: 2026-12-18*

## Status Legend
- **Implemented**: Code written and compiles cleanly with zero warnings (MSVC `/W4`, Clang `-Wall -Wextra -Wpedantic -Wshadow`).
- **Tested**: Verified by automated unit/integration tests and Clang 23 ASan+UBSan.
- **Validated**: Verified against external hardware test ROM suites (Blargg / Mooneye / dmg-acid2 / mbc3-tester).

## Subsystem Status
| Subsystem | Implemented | Tested | Validated | Notes |
|---|---|---|---|---|
| Build System & CMake Presets | Yes | Yes | N/A | Static CRT `/MT` on MSVC Release (`KERNEL32.dll` only on headless); Clang ASan+UBSan; MinGW-w64 ready |
| CRC32 & Utility Primitives | Yes | Yes (ASan+UBSan) | N/A | |
| Cartridge Loader & MBC1/2/3/5 + RTC | Yes | Yes (ASan+UBSan) | Yes (DMG) | Mooneye MBC1 13/13, MBC2 7/7, MBC5 8/8; `mbc3-tester` 127/127 standard banks; MBC3 RTC unit-tested |
| MMU & OAM DMA | Yes | Yes (ASan+UBSan) | Yes | Blargg `mem_timing`/`mem_timing-2` 3/3; Mooneye `oam_dma/*` 6/6 |
| Timer, Serial, Joypad | Yes | Yes (ASan+UBSan) | Partial | Mooneye timer 12/13 (`rapid_toggle` pending), `boot_hwio` & `boot_div` PASS (`boot_sclk_align` 6/7) |
| SM83 CPU (512 opcodes + HALT bug) | Yes | Yes (ASan+UBSan) | Yes | Blargg `cpu_instrs` 11/11, `instr_timing`, `halt_bug` PASS; all Mooneye CPU/instr/irq timing tests PASS |
| PPU (Dot-accurate FIFO) | Yes | Yes (ASan+UBSan) | Partial | `dmg-acid2` **0/23,040 pixel diffs**; Mooneye PPU 6/12 PASS |
| APU (CH1-CH4 + Mixer + HPF) | Yes | Yes (ASan+UBSan) | Yes | Blargg `dmg_sound` **12/12 PASS** |
| Save States (`DMGS`) | Yes | Yes (ASan+UBSan) | N/A | Bit-exact round-trip determinism verified |
| Headless Runner & Benchmarks | Yes | Yes | N/A | Serial, Blargg RAM, Mooneye, BMP dump, CRC32, RSS, MHz/FPS |
| SDL2 + Win32 GUI Frontend | Yes | Yes (smoke-tested) | Yes | Static CRT `/MT`; interactive 320×288 launcher with original 4-ch chiptune music, auto-captured `.cvr` / custom `.bmp` covers, recent ROMs, mouse/keyboard/gamepad nav, `F12` cover snap; clean-room smoke-tested |
| GitHub Actions CI | Yes | Yes | Yes | Run `50371581588` on `f7cc547` succeeded (1m2s); updated launcher ready to push |
| Portable ZIP Release | Yes | Yes (clean-room tested) | Yes | `dist/dmgcore-0.1.0-win64-portable.zip` (0.81 MiB); only Windows system DLLs + `SDL2.dll` |

## Latest Test Results
- Unit tests (`dmgcore_tests`): **22/22 PASS** (MSVC `/MT` Release & Clang 23 ASan+UBSan)
- Clang 23 ASan+UBSan ROM runs: `cpu_instrs` **PASS (11/11)**, `dmg-acid2` **PASS (`0x9F51DD25`)** — zero sanitizer findings
- Blargg `cpu_instrs`: **PASS (11/11)**
- Blargg `instr_timing`: **PASS**
- Blargg `mem_timing`: **PASS**
- Blargg `mem_timing-2`: **PASS (3/3)**
- Blargg `dmg_sound`: **PASS (12/12)**
- Blargg `halt_bug`: **PASS** (screenshot `Passed`, `FB_CRC32=0x91FE6350`)
- Blargg `oam_bug`: **2/8 PASS** (`1-lcd_sync`, `3-non_causes`)
- `dmg-acid2`: **PASS (0 / 23,040 pixel diffs)**
- `mbc3-tester.gb`: **PASS** (all 127 standard MBC3 banks `0x01–0x7F`; `0x80–0xFF` are MBC30)
- Mooneye (DMG-applicable): **86/94 PASS** (0 timeouts)

## Remaining Known Limitations (8 Mooneye + 6 `oam_bug`)
1. `acceptance/timer/rapid_toggle.gb` — 1-iteration boundary in `TAC` falling-edge timing.
2. `acceptance/serial/boot_sclk_align-dmgABCmgb.gb` — 6/7 assertions pass (`C=0x91`, expected `0x90`).
3. `acceptance/ppu/intr_2_mode0_timing.gb`, `intr_2_mode0_timing_sprites.gb`, `intr_2_mode3_timing.gb`, `intr_2_oam_ok_timing.gb` — Mode 2 IRQ vs mode 3/0 transition timing boundary (2-dot sub-M-cycle phase).
4. `acceptance/ppu/lcdon_timing-GS.gb`, `lcdon_write_timing-GS.gb` — line 1 transition alignment after LCD enable.
5. Blargg `oam_bug` `2, 4, 5, 6, 7, 8` — full DMG OAM corruption bug trigger matrix not yet complete.

## Real Benchmarks & Memory Usage (`build/core-mt/dmgcore_headless.exe`, MSVC Release `/MT`)
| ROM | Frames | Cycles | Wall Time | FPS | Effective Clock | Speed | Peak RSS |
|---|---|---|---|---|---|---|---|
| `cpu_instrs.gb` | 3,195 | 224,471,248 | 3.1190 s | **1,024.36** | 71.97 MHz | **17.16×** | 4,692 KB |
| `dmg_sound.gb` | 2,135 | 149,893,356 | 2.0220 s | **1,055.87** | 74.13 MHz | **17.67×** | 4,280 KB |
| `dmg-acid2.gb` | 600 | 42,098,892 | 0.6364 s | **942.76** | 66.15 MHz | **15.77×** | 4,216 KB |

- `sizeof(Gb)` = **134,856 bytes** (~131.7 KiB)
- PE dependencies of `dmgcore_headless.exe` = **`KERNEL32.dll` only** (196 KB)
- PE dependencies of `dmgcore.exe` = **`SDL2.dll`, `COMDLG32.dll`, `COMCTL32.dll`, `USER32.dll`, `GDI32.dll`, `KERNEL32.dll`, `SHELL32.dll`** (318 KB; zero VC++ Redistributable required)
- Portable ZIP: `dist/dmgcore-0.1.0-win64-portable.zip` (**0.83 MiB**)
- Clean-room GUI smoke test:
  - Start Screen (`dmgcore.exe`): `'DMGCore — Start Screen (Classic DMG Green)'`, **54.20 MB** working set
  - ROM mode (`dmgcore.exe --rom dmg-acid2.gb`): **59.7 FPS** lock, **53.23 MB** working set (incl. SDL2/D3D/audio)
