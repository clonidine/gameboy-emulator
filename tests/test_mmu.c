#include "test_framework.h"

static int test_mmu_echo_and_unused_bits(void) {
    Gb *gb = test_make_gb(0x00, 0x00, 0x8000u);
    gb_mem_write_raw(gb, 0xC123u, 0xABu);
    TEST_ASSERT_EQ_U32(gb_mem_read_raw(gb, 0xE123u), 0xABu);
    gb_mem_write_raw(gb, 0xE234u, 0xCDu);
    TEST_ASSERT_EQ_U32(gb_mem_read_raw(gb, 0xC234u), 0xCDu);

    gb_mem_write_raw(gb, 0xFF0Fu, 0x03u);
    TEST_ASSERT_EQ_U32(gb_mem_read_raw(gb, 0xFF0Fu), 0xE3u);
    gb_mem_write_raw(gb, 0xFF07u, 0x05u);
    TEST_ASSERT_EQ_U32(gb_mem_read_raw(gb, 0xFF07u), 0xFDu);
    gb_mem_write_raw(gb, 0xFFFFu, 0xFFu);
    TEST_ASSERT_EQ_U32(gb_mem_read_raw(gb, 0xFFFFu), 0xFFu);
    gb_destroy(gb);
    return 0;
}

static int test_mmu_oam_dma(void) {
    Gb *gb = test_make_gb(0x00, 0x00, 0x8000u);
    /* Turn LCD off so OAM reads are purely governed by DMA */
    gb_mem_write_raw(gb, 0xFF40u, 0x00u);
    for (uint16_t i = 0; i < 160u; ++i) {
        gb->mmu.wram[i] = (uint8_t)(i ^ 0x5Au);
    }

    /* Trigger DMA from 0xC000 */
    gb_mem_write_raw(gb, 0xFF46u, 0xC0u);
    TEST_ASSERT(gb->mmu.dma.pending);
    TEST_ASSERT(!gb->mmu.dma.bus_locked);

    /* 1 M-cycle startup delay */
    gb_tick_mcycle(gb);
    TEST_ASSERT(!gb->mmu.dma.bus_locked);

    /* Next 160 M-cycles transfer all 160 bytes while OAM stays locked */
    for (int i = 0; i < 160; ++i) {
        gb_tick_mcycle(gb);
        TEST_ASSERT_EQ_U32(gb_mem_read_raw(gb, 0xFE00u), 0xFFu);
    }
    /* One more M-cycle releases the OAM bus */
    gb_tick_mcycle(gb);
    TEST_ASSERT(!gb->mmu.dma.active);
    TEST_ASSERT(!gb->mmu.dma.bus_locked);

    for (uint16_t i = 0; i < 160u; ++i) {
        TEST_ASSERT_EQ_U32(gb_mem_read_raw(gb, (uint16_t)(0xFE00u + i)), (uint8_t)(i ^ 0x5Au));
    }
    gb_destroy(gb);
    return 0;
}

int run_mmu_tests(void) {
    RUN_TEST(test_mmu_echo_and_unused_bits);
    RUN_TEST(test_mmu_oam_dma);
    return 0;
}
