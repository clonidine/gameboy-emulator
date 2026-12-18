# DMGCore — Architecture

## Overview
DMGCore is split into three clean layers:
1. **`dmgcore` (Static C17 Library)** — Zero external dependencies. Implements the entire DMG-01 hardware core with manual memory management and deterministic state.
2. **`dmgcore_headless` (CLI Executable)** — Zero-SDL2 runner for automated conformance tests (Blargg serial output, Mooneye `LD B, B` breakpoint detection), BMP screenshot dumps, and performance benchmarks.
3. **`dmgcore` (SDL2 + Win32 GUI Executable)** — Interactive desktop emulator providing video, stereo audio, keyboard/gamepad input, resize/fullscreen, drag-and-drop, native Win32 menu bar, ROM file picker, volume/channel/palette/controls settings dialog, and portable `dmgcore.ini` configuration.

## Master Timing Model
- DMG-01 master clock: `4,194,304 Hz` (T-cycles / dots).
- 1 M-cycle = 4 T-cycles (`1,048,576 Hz`).
- Every CPU memory read, memory write, and internal delay invokes `gb_tick_mcycle(gb)`, which steps all subsystems by exactly 4 T-cycles in lockstep:
  1. Timer (4 T-cycle ticks, falling-edge `TIMA` increment, delayed overflow reload)
  2. OAM DMA (startup delay + 1 byte transferred per M-cycle)
  3. Serial (internal 8192 Hz clock = 1 bit per 512 T-cycles)
  4. PPU (4 dots per M-cycle)
  5. APU (4 T-cycles per M-cycle; frame sequencer clocked by DIV bit 12 falling edge)
- This guarantees mid-instruction hardware interactions (timer reloads, STAT IRQs, VRAM/OAM locks, DMA bus conflicts, APU register timing) occur on the exact M-cycle observed by real hardware.

## Subsystem Breakdown

### Cartridge & MBC (`cart.h`, `cart.c`, `mbc.c`)
- Parses header fields (`0x0100–0x014F`): title, CGB flag, cartridge type, ROM size, RAM size, header checksum.
- Supported mappers:
  - ROM ONLY (`0x00`, `0x08`, `0x09`)
  - MBC1 (`0x01–0x03`) including Mode 0/1 banking, bank-0-to-1 remap, and MBC1M multicart detection
  - MBC2 (`0x05–0x06`) with bit-8 address decoding and 512x4-bit internal RAM
  - MBC3 (`0x0F–0x13`) with 7-bit ROM bank, 4 RAM banks, full RTC registers (`0x08–0x0C`), latch (`0x00->0x01`), halt/carry flags, and injectable clock source
  - MBC5 (`0x19–0x1E`) with 9-bit ROM bank (bank 0 selectable in `0x4000–0x7FFF`), 4-bit RAM bank, rumble register tracking
- Atomic battery save writing (`.sav`, temp file + rename); MBC3 RTC state persisted with Unix timestamp in a 48-byte trailer compatible with standard emulator layouts (also resilient to raw RAM-only `.sav` files).

### Memory Map & MMU (`mmu.h`, `mmu.c`)
- `0x0000–0x7FFF`: Cartridge ROM via MBC
- `0x8000–0x9FFF`: 8 KB VRAM (Mode 3 access restriction)
- `0xA000–0xBFFF`: Cartridge External RAM / RTC via MBC
- `0xC000–0xDFFF`: 8 KB WRAM
- `0xE000–0xFDFF`: Echo RAM (mirrors `0xC000–0xDDFF`)
- `0xFE00–0xFE9F`: 160-byte OAM (Mode 2/3 & DMA access restriction)
- `0xFEA0–0xFEFF`: Prohibited range (DMG returns `0x00` when unlocked, `0xFF` when OAM locked; writes ignored)
- `0xFF00–0xFF7F`: Hardware I/O registers with exact unused-bit masking on read
- `0xFF80–0xFFFE`: 127-byte HRAM
- `0xFFFF`: `IE` register (all 8 bits preserved on DMG read/write)
- Active OAM DMA enforces 1 M-cycle startup delay, 160 M-cycle transfer, and DMG bus conflicts.

### SM83 CPU (`cpu.h`, `cpu.c`)
- Post-boot DMG-01 register state (`AF=0x01B0, BC=0x0013, DE=0x00D8, HL=0x014D, SP=0xFFFE, PC=0x0100`).
- Optional DMG boot ROM execution path (user-supplied file only; none bundled).
- Complete 256 base + 256 `CB` opcode tables implemented directly from Pan Docs / SM83 spec.
- Exact `DAA`, `ADD SP, e`, `LD HL, SP+e`, `EI`/`DI` delay, `HALT` bug, `STOP`, and `IE`-push interrupt cancellation/dispatch behavior.

### PPU (`ppu.h`, `ppu.c`)
- Dot-accurate pixel FIFO renderer producing 160x144 2-bit shade indices (`0..3`) and ARGB8888 output using selectable DMG palettes.
- 456 dots/scanline, 154 scanlines/frame (70,224 dots/frame = `59.7275 Hz`).
- Mode 2 OAM scan (10 sprites/line limit, X-coordinate + OAM-index DMG priority).
- Mode 3 pixel transfer: BG/Window FIFO + Sprite FIFO, `SCX % 8` discard, `WY` latch + internal window line counter, 8x8/8x16 sprites, X/Y flip, BG-over-OBJ priority, mid-scanline register updates.
- Shared rising-edge `STAT` IRQ line with STAT blocking.
- Line 153 `LY=0` quirk and LCD disable/enable behavior.

### APU (`apu.h`, `apu.c`)
- CH1 (Square + Sweep + Envelope + Length), CH2 (Square + Envelope + Length), CH3 (Wave RAM + Volume Shift + Length + DMG quirks), CH4 (LFSR Noise + Envelope + Length).
- 512 Hz frame sequencer clocked from DIV bit 12 falling edge.
- Exact DMG NRxx register read masks and NR52 power-off behavior (preserving length counters on DMG).
- Box-averaged downsampling to 48 kHz stereo float with analog DC-blocking high-pass filter.

### Save States (`savestate.h`, `savestate.c`)
- Explicit little-endian binary serialization (no raw struct dumps).
- Magic `"DMGS"`, format version, ROM header hash check, payload CRC32 integrity check.
- Captures full deterministic machine state: CPU, MMU, VRAM, WRAM, OAM, HRAM, I/O, Timer, Serial, Joypad, PPU (including internal FIFO/scanline state), APU, and Cart MBC/RAM/RTC.

### Frontend & Win32 UI (`src/platform/`)
- SDL2 2.32.10 video (`SDL_TEXTUREACCESS_STREAMING` nearest-neighbor scaling, 10:9 aspect ratio, optional integer scaling, fullscreen), audio (lock-free SPSC ring buffer driving `SDL_AudioCallback`), keyboard + `SDL_GameController` hotplugging, drag-and-drop.
- Native Win32 menu bar and Settings dialog (`win32_ui.c`) with `GetOpenFileNameW`, volume slider, mute, per-channel toggles, palette selection, scaling options, interactive key/button remapping, save/load slots 0–9, recent ROMs.
- Portable `dmgcore.ini` saved beside the executable.
