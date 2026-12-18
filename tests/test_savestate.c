#include "test_framework.h"

static int test_savestate_roundtrip_determinism(void) {
    Gb *gb = test_make_gb(0x03u, 0x02u, 0x8000u);
    /* Simple looping program mutating A, HL, WRAM */
    const uint8_t prog[] = {
        0x21, 0x00, 0xC0, /* LD HL, 0xC000 */
        0x3C,             /* INC A */
        0x22,             /* LD (HL+), A */
        0x18, 0xFC,       /* JR -4 */
    };
    memcpy(gb->cart.rom + 0x0100u, prog, sizeof(prog));

    gb_run_frame(gb);
    gb_run_frame(gb);

    uint8_t *state = NULL;
    size_t state_size = 0u;
    TEST_ASSERT_EQ_U32(gb_state_save_buffer(gb, &state, &state_size), GB_OK);
    TEST_ASSERT(state != NULL && state_size > 20u);

    /* Run 2 more frames and snapshot reference */
    gb_run_frame(gb);
    gb_run_frame(gb);
    uint8_t ref_a = gb->cpu.a;
    uint16_t ref_pc = gb->cpu.pc;
    uint64_t ref_cyc = gb->total_tcycles;
    uint8_t ref_wram[256];
    memcpy(ref_wram, gb->mmu.wram, sizeof(ref_wram));

    /* Load saved state and run 2 more frames -> must match bit-for-bit */
    TEST_ASSERT_EQ_U32(gb_state_load_buffer(gb, state, state_size), GB_OK);
    gb_run_frame(gb);
    gb_run_frame(gb);
    TEST_ASSERT_EQ_U32(gb->cpu.a, ref_a);
    TEST_ASSERT_EQ_U32(gb->cpu.pc, ref_pc);
    TEST_ASSERT(gb->total_tcycles == ref_cyc);
    TEST_ASSERT(memcmp(gb->mmu.wram, ref_wram, sizeof(ref_wram)) == 0);

    /* Corrupt payload -> must reject with GB_ERR_STATE_CORRUPT */
    state[state_size - 1u] ^= 0xFFu;
    TEST_ASSERT_EQ_U32(gb_state_load_buffer(gb, state, state_size), GB_ERR_STATE_CORRUPT);

    free(state);
    gb_destroy(gb);
    return 0;
}

int run_savestate_tests(void) {
    RUN_TEST(test_savestate_roundtrip_determinism);
    return 0;
}
