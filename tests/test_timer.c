#include "test_framework.h"

static int test_timer_basic_and_overflow(void) {
    Gb *gb = test_make_gb(0x00, 0x00, 0x8000u);
    gb->timer.div_counter = 0u;
    gb->timer.prev_mux_bit = false;
    gb_mem_write_raw(gb, 0xFF06u, 0x42u); /* TMA = 0x42 */
    gb_mem_write_raw(gb, 0xFF05u, 0xFEu); /* TIMA = 0xFE */
    gb_mem_write_raw(gb, 0xFF07u, 0x05u); /* Enable, select bit 3 (16 T-cycles / increment) */
    gb->mmu.if_reg = 0u;

    /* After 16 T-cycles (4 M-cycles): TIMA -> 0xFF */
    for (int i = 0; i < 4; ++i) {
        gb_tick_mcycle(gb);
    }
    TEST_ASSERT_EQ_U32(gb->timer.tima, 0xFFu);

    /* After 16 more T-cycles: TIMA overflows to 0x00 (4 T-cycle delay pending) */
    for (int i = 0; i < 4; ++i) {
        gb_tick_mcycle(gb);
    }
    TEST_ASSERT_EQ_U32(gb->timer.tima, 0x00u);
    TEST_ASSERT_EQ_U32(gb->mmu.if_reg & GB_IF_TIMER, 0u);
    TEST_ASSERT(gb->timer.overflow_pending);

    /* After 1 more M-cycle: reloads TMA and sets IF bit 2 */
    gb_tick_mcycle(gb);
    TEST_ASSERT_EQ_U32(gb->timer.tima, 0x42u);
    TEST_ASSERT_EQ_U32(gb->mmu.if_reg & GB_IF_TIMER, GB_IF_TIMER);
    gb_destroy(gb);
    return 0;
}

static int test_timer_div_write_glitch(void) {
    Gb *gb = test_make_gb(0x00, 0x00, 0x8000u);
    gb->timer.div_counter = 0x0008u; /* Bit 3 is 1 */
    gb->timer.tima = 0x10u;
    gb_mem_write_raw(gb, 0xFF07u, 0x05u); /* Enables bit 3 -> prev_mux_bit becomes true */
    /* Resetting DIV drops bit 3 from 1 -> 0, incrementing TIMA! */
    gb_mem_write_raw(gb, 0xFF04u, 0x00u);
    TEST_ASSERT_EQ_U32(gb->timer.tima, 0x11u);
    gb_destroy(gb);
    return 0;
}

static int test_timer_tima_cancel_overflow(void) {
    Gb *gb = test_make_gb(0x00, 0x00, 0x8000u);
    gb->timer.div_counter = 0x0008u;
    gb->timer.tma = 0xAAu;
    gb->timer.tima = 0xFFu;
    gb->mmu.if_reg = 0u;
    gb_mem_write_raw(gb, 0xFF07u, 0x05u);
    gb_mem_write_raw(gb, 0xFF04u, 0x00u); /* Falling edge overflows TIMA -> pending */
    TEST_ASSERT(gb->timer.overflow_pending);
    gb_mem_write_raw(gb, 0xFF05u, 0x55u); /* Cancel reload! */
    gb_tick_mcycle(gb);
    gb_tick_mcycle(gb);
    TEST_ASSERT_EQ_U32(gb->timer.tima, 0x55u);
    TEST_ASSERT_EQ_U32(gb->mmu.if_reg & GB_IF_TIMER, 0u);
    gb_destroy(gb);
    return 0;
}

int run_timer_tests(void) {
    RUN_TEST(test_timer_basic_and_overflow);
    RUN_TEST(test_timer_div_write_glitch);
    RUN_TEST(test_timer_tima_cancel_overflow);
    return 0;
}
