# DMGCore — Testing & Conformance Results

*Last updated: 2026-12-18*

## Automated Test Layers
1. **Unit & Integration Tests (`dmgcore_tests`)** — pure C17 test suite covering CPU (reset state, DAA, `ADD SP,e`/`LD HL,SP+e`, HALT bug, EI/DI delay, IE-push cancellation, CB ops), MMU/OAM DMA (160-cycle lock, echo RAM, unused bits), Timer (falling-edge, overflow delay, DIV reset glitch, TIMA cancel), PPU (frame timing, STAT IRQ blocking, BG/sprite render), APU (power-off retention, audio output, sweep overflow), MBC1/2/3(+RTC+battery persistence)/5(9-bit+bank 0+rumble), and Save State round-trip determinism & corruption rejection.
2. **Sanitizers (Clang 23 ASan + UBSan)** — zero warnings (`-Wall -Wextra -Wpedantic -Wshadow`), zero ASan errors, zero UBSan errors.
3. **External Public Conformance Suites** (downloaded via `scripts/fetch_test_roms.py` from `c-sp/game-boy-test-roms` v7.0 into gitignored `build/test_roms/`):
   - Blargg: `cpu_instrs`, `instr_timing`, `mem_timing`, `mem_timing-2`, `dmg_sound`, `halt_bug`, `oam_bug`
   - Mooneye Test Suite: DMG-applicable `acceptance/*` and `emulator-only/mbc1`, `mbc2`, `mbc5`
   - `dmg-acid2`: exact pixel comparison against `dmg-acid2-dmg.png`
   - `mbc3-tester`: visual grid verification of MBC3 bank switching

## Recorded Results (Real Runs)

### Unit & Integration Tests (`dmgcore_tests`)
- **MSVC 19.51 Release (`/W4`, static CRT `/MT`)**: **22 / 22 PASS**
- **Clang 23.1.6 Debug (ASan + UBSan, `-Wall -Wextra -Wpedantic -Wshadow`)**: **22 / 22 PASS**

### Clang 23 ASan + UBSan ROM Runs
- Blargg `cpu_instrs`: **PASS** (`01:ok..11:ok`, exit code `0`, zero sanitizer findings)
- `dmg-acid2`: **PASS** (`FB_CRC32=0x9F51DD25`, exit code `0`, zero sanitizer findings)

### Blargg Suites (`dmgcore_headless.exe`, MSVC Release)
| Suite | Result | Details |
|---|---|---|
| `cpu_instrs` | **PASS (11/11)** | `01:ok..11:ok` |
| `instr_timing` | **PASS** | |
| `mem_timing` | **PASS** | |
| `mem_timing-2` | **PASS (3/3)** | `01-read_timing`, `02-write_timing`, `03-modify_timing` |
| `dmg_sound` | **PASS (12/12)** | `01` through `12` all pass (`03-trigger` verified with `--frames 2000`) |
| `halt_bug` | **PASS** | Verified rendered output (`Passed`, `FB_CRC32=0x91FE6350`) |
| `oam_bug` | **PARTIAL (2/8)** | `1-lcd_sync` PASS, `3-non_causes` PASS; `2,4,5,6,7,8` fail (known DMG OAM corruption bug limitation) |

### Visual PPU Conformance
| Test | Result | Details |
|---|---|---|
| `dmg-acid2` | **PASS** | **0 / 23,040 pixel diffs** vs official `dmg-acid2-dmg.png` (`FB_CRC32=0x9F51DD25`) |

### MBC3 External Verification
| Test | Result | Details |
|---|---|---|
| `mbc3-tester.gb` | **PASS (standard MBC3)** | All 127 standard MBC3 switchable banks (`0x01–0x7F`, grid `0x00–0x7E`) show checkmarks; `0x7F–0xFF` require MBC30 (8-bit, 4 MiB) which is outside DMG MBC3 scope |

### Mooneye Test Suite — DMG-applicable (`86 / 94 PASS`, 0 timeouts)
- **Passing (86)**:
  - `emulator-only/mbc1/*`: **13 / 13** (incl. `multicart_rom_8Mb`)
  - `emulator-only/mbc2/*`: **7 / 7**
  - `emulator-only/mbc5/*`: **8 / 8** (incl. `rom_64Mb`)
  - `acceptance/oam_dma/*`, `oam_dma_start`, `oam_dma_timing`, `oam_dma_restart`: **6 / 6**
  - `acceptance/bits/*`: **3 / 3** (`mem_oam`, `reg_f`, `unused_hwio-GS`)
  - `acceptance/timer/*`: **12 / 13** (all except `rapid_toggle`)
  - `acceptance/ppu/*`: **6 / 12** (`hblank_ly_scx_timing-GS`, `intr_1_2_timing-GS`, `intr_2_0_timing`, `stat_irq_blocking`, `stat_lyc_onoff`, `vblank_stat_intr-GS`)
  - `acceptance/boot_div-dmgABCmgb`, `boot_hwio-dmgABCmgb`, `boot_regs-dmgABC`
  - `acceptance/instr/daa`, `interrupts/ie_push`, `intr_timing`, `if_ie_registers`, `div_timing`
  - `acceptance/di_timing-GS`, `ei_sequence`, `ei_timing`, `rapid_di_ei`
  - `acceptance/halt_ime0_ei`, `halt_ime0_nointr_timing`, `halt_ime1_timing`, `halt_ime1_timing2-GS`
  - `acceptance/add_sp_e_timing`, `ld_hl_sp_e_timing`, `push_timing`, `pop_timing`
  - `acceptance/call_timing`, `call_timing2`, `call_cc_timing`, `call_cc_timing2`
  - `acceptance/jp_timing`, `jp_cc_timing`, `ret_timing`, `ret_cc_timing`, `reti_timing`, `reti_intr_timing`, `rst_timing`
- **Failing (8)**:
  - `acceptance/timer/rapid_toggle.gb` (1-iteration boundary in `TAC` write glitch timing)
  - `acceptance/serial/boot_sclk_align-dmgABCmgb.gb` (6/7 assertions pass; `C=0x91`, expected `0x90`)
  - `acceptance/ppu/intr_2_mode0_timing.gb`, `intr_2_mode0_timing_sprites.gb`, `intr_2_mode3_timing.gb`, `intr_2_oam_ok_timing.gb` (Mode 2 STAT IRQ vs mode transition phase)
  - `acceptance/ppu/lcdon_timing-GS.gb`, `lcdon_write_timing-GS.gb` (line 1 transition alignment after LCD enable)
