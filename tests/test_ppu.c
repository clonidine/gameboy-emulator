#include "test_framework.h"

static int test_ppu_frame_timing_and_vblank(void) {
    Gb *gb = test_make_gb(0x00, 0x00, 0x8000u);
    gb->mmu.if_reg = 0u;
    /* Run exactly 1 full frame (70,224 T-cycles = 17,556 M-cycles) */
    for (uint32_t m = 0; m < GB_FRAME_DOTS / 4u; ++m) {
        gb_tick_mcycle(gb);
    }
    TEST_ASSERT_EQ_U32(gb->ppu.frame_count, 1u);
    TEST_ASSERT_EQ_U32(gb->ppu.ly, 0u);
    TEST_ASSERT((gb->mmu.if_reg & GB_IF_VBLANK) != 0u);
    gb_destroy(gb);
    return 0;
}

static int test_ppu_stat_irq_blocking(void) {
    Gb *gb = test_make_gb(0x00, 0x00, 0x8000u);
    gb->mmu.if_reg = 0u;
    /* Enable LYC=LY and Mode 2 STAT IRQs simultaneously */
    gb_mem_write_raw(gb, 0xFF45u, 0u);
    gb_mem_write_raw(gb, 0xFF41u, 0x60u); /* LYC + Mode 2 */
    TEST_ASSERT((gb->mmu.if_reg & GB_IF_STAT) != 0u);
    /* Clear IF and ensure staying in Mode 2 with LYC==LY doesn't re-trigger */
    gb->mmu.if_reg = 0u;
    gb_tick_mcycle(gb);
    TEST_ASSERT_EQ_U32(gb->mmu.if_reg & GB_IF_STAT, 0u);
    gb_destroy(gb);
    return 0;
}

static int test_ppu_bg_and_sprite_render(void) {
    Gb *gb = test_make_gb(0x00, 0x00, 0x8000u);
    /* Turn LCD off to write VRAM/OAM cleanly */
    gb_mem_write_raw(gb, 0xFF40u, 0x00u);
    /* Tile 1: solid color 1 (lo=0xFF, hi=0x00) */
    for (int row = 0; row < 8; ++row) {
        gb->mmu.vram[16 + row * 2] = 0xFFu;
        gb->mmu.vram[16 + row * 2 + 1] = 0x00u;
    }
    /* Tile 2 (sprite): solid color 3 (lo=0xFF, hi=0xFF) */
    for (int row = 0; row < 8; ++row) {
        gb->mmu.vram[32 + row * 2] = 0xFFu;
        gb->mmu.vram[32 + row * 2 + 1] = 0xFFu;
    }
    /* Fill BG map 0x9800 with tile 1 */
    memset(&gb->mmu.vram[0x1800], 1u, 32u * 32u);
    /* Place sprite 0 at screen (8, 8) => OAM (y=24, x=16) with tile 2 */
    gb->mmu.oam[0] = 24u;
    gb->mmu.oam[1] = 16u;
    gb->mmu.oam[2] = 2u;
    gb->mmu.oam[3] = 0u; /* OBP0, above BG */

    gb_mem_write_raw(gb, 0xFF47u, 0xE4u); /* BGP identity 0,1,2,3 */
    gb_mem_write_raw(gb, 0xFF48u, 0xE4u); /* OBP0 identity 0,1,2,3 */
    gb_mem_write_raw(gb, 0xFF40u, 0x93u); /* LCD on, BG+OBJ on, 0x8000 tile data */

    /* Frame 1 is blanked after LCD enable; run 2 full frames */
    for (uint32_t m = 0; m < (GB_FRAME_DOTS / 4u) * 2u; ++m) {
        gb_tick_mcycle(gb);
    }
    /* Background pixel at (0,0) must be shade 1 */
    TEST_ASSERT_EQ_U32(gb->ppu.shade_fb[0], 1u);
    /* Sprite pixel at (8,8) must be shade 3 */
    TEST_ASSERT_EQ_U32(gb->ppu.shade_fb[8 * GB_SCREEN_W + 8], 3u);
    /* Background pixel beside sprite at (20,8) must be shade 1 */
    TEST_ASSERT_EQ_U32(gb->ppu.shade_fb[8 * GB_SCREEN_W + 20], 1u);
    gb_destroy(gb);
    return 0;
}

int run_ppu_tests(void) {
    RUN_TEST(test_ppu_frame_timing_and_vblank);
    RUN_TEST(test_ppu_stat_irq_blocking);
    RUN_TEST(test_ppu_bg_and_sprite_render);
    return 0;
}
