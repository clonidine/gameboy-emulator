# DMGCore — Testing & Conformance Strategy

## Layers of Verification
1. **Unit & Integration Tests (`dmgcore_tests`)**: Pure C17 tests covering SM83 CPU opcodes/flags/DAA/HALT bug/interrupts, MMU/OAM DMA/unused bits, Timer falling-edge & reload glitches, MBC1/2/3(+RTC)/5 banking, PPU FIFO/window/sprites/STAT IRQ, APU channels/length/envelope/sweep/wave RAM, Save State round-trip determinism.
2. **Sanitizer Verification**: Clang 23 with `-fsanitize=address,undefined` on `dmgcore`, `dmgcore_headless`, and `dmgcore_tests`.
3. **External Conformance ROM Suites** (fetched locally into gitignored `build/test_roms/` via `scripts/fetch_test_roms.py`, never committed):
   - Blargg `gb-test-roms`: `cpu_instrs`, `instr_timing`, `mem_timing`, `mem_timing-2`, `halt_bug`, `oam_bug`, `dmg_sound`
   - Mooneye Test Suite (`mts-20240926`): `acceptance/*` (DMG-applicable tests) and `emulator-only/mbc1/*`, `mbc2/*`, `mbc5/*`
   - `dmg-acid2`: PPU visual accuracy check (automated pixel comparison against reference image / exact SHA verification once visually checked)
4. **End-to-End Release Smoke Test**: Extract portable ZIP into an isolated folder, verify `dmgcore.exe` launches cleanly with only `SDL2.dll` beside it, run headless tests and benchmarks against Release binary.

## Recorded Results
*(Will be populated with real executed results as each test suite runs.)*
