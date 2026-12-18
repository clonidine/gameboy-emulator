#include "test_framework.h"

static void put_prog(Gb *gb, uint16_t addr, const uint8_t *code, size_t len) {
    memcpy(gb->cart.rom + addr, code, len);
}

static int test_cpu_reset_state(void) {
    Gb *gb = test_make_gb(0x00, 0x00, 0x8000u);
    TEST_ASSERT(gb != NULL);
    TEST_ASSERT_EQ_U32(gb->cpu.a, 0x01u);
    TEST_ASSERT_EQ_U32(gb->cpu.f, 0xB0u);
    TEST_ASSERT_EQ_U32(gb->cpu.b, 0x00u);
    TEST_ASSERT_EQ_U32(gb->cpu.c, 0x13u);
    TEST_ASSERT_EQ_U32(gb->cpu.d, 0x00u);
    TEST_ASSERT_EQ_U32(gb->cpu.e, 0xD8u);
    TEST_ASSERT_EQ_U32(gb->cpu.h, 0x01u);
    TEST_ASSERT_EQ_U32(gb->cpu.l, 0x4Du);
    TEST_ASSERT_EQ_U32(gb->cpu.sp, 0xFFFEu);
    TEST_ASSERT_EQ_U32(gb->cpu.pc, 0x0100u);
    gb_destroy(gb);
    return 0;
}

static int test_cpu_daa(void) {
    Gb *gb = test_make_gb(0x00, 0x00, 0x8000u);
    /* ADD 0x15 + 0x27 -> 0x3C -> DAA -> 0x42 */
    const uint8_t prog[] = {
        0x3E, 0x15, /* LD A, 0x15 */
        0xC6, 0x27, /* ADD A, 0x27 */
        0x27,       /* DAA */
        0x3E, 0x99, /* LD A, 0x99 */
        0xC6, 0x01, /* ADD A, 0x01 */
        0x27,       /* DAA -> 0x00, Z=1, C=1 */
        0x3E, 0x15, /* LD A, 0x15 */
        0xD6, 0x07, /* SUB A, 0x07 -> 0x0E, N=1, H=1 */
        0x27,       /* DAA -> 0x08, N=1, H=0 */
    };
    put_prog(gb, 0x0100u, prog, sizeof(prog));
    gb_step(gb); gb_step(gb); gb_step(gb);
    TEST_ASSERT_EQ_U32(gb->cpu.a, 0x42u);
    TEST_ASSERT_EQ_U32(gb->cpu.f, 0x00u);

    gb_step(gb); gb_step(gb); gb_step(gb);
    TEST_ASSERT_EQ_U32(gb->cpu.a, 0x00u);
    TEST_ASSERT_EQ_U32(gb->cpu.f, GB_FLAG_Z | GB_FLAG_C);

    gb_step(gb); gb_step(gb); gb_step(gb);
    TEST_ASSERT_EQ_U32(gb->cpu.a, 0x08u);
    TEST_ASSERT_EQ_U32(gb->cpu.f, GB_FLAG_N);
    gb_destroy(gb);
    return 0;
}

static int test_cpu_add_sp_e_flags(void) {
    Gb *gb = test_make_gb(0x00, 0x00, 0x8000u);
    const uint8_t prog[] = {
        0x31, 0xF8, 0xFF, /* LD SP, 0xFFF8 */
        0xE8, 0x08,       /* ADD SP, +8 -> 0x0000, H=1, C=1, Z=0, N=0 */
        0xF8, 0xFE,       /* LD HL, SP-2 -> 0xFFFE, H=0, C=0 */
    };
    put_prog(gb, 0x0100u, prog, sizeof(prog));
    TEST_ASSERT_EQ_U32(gb_step(gb), 12u);
    TEST_ASSERT_EQ_U32(gb_step(gb), 16u);
    TEST_ASSERT_EQ_U32(gb->cpu.sp, 0x0000u);
    TEST_ASSERT_EQ_U32(gb->cpu.f, GB_FLAG_H | GB_FLAG_C);
    TEST_ASSERT_EQ_U32(gb_step(gb), 12u);
    TEST_ASSERT_EQ_U32(((uint16_t)gb->cpu.h << 8) | gb->cpu.l, 0xFFFEu);
    TEST_ASSERT_EQ_U32(gb->cpu.f, 0x00u);
    gb_destroy(gb);
    return 0;
}

static int test_cpu_halt_bug(void) {
    Gb *gb = test_make_gb(0x00, 0x00, 0x8000u);
    /* IME=0, IE=1, IF=1 -> HALT triggers HALT bug: next opcode byte read twice! */
    const uint8_t prog[] = {
        0xF3, /* DI */
        0x76, /* HALT (bug triggers) */
        0x3C, /* INC A (executed twice because PC fails to increment on first fetch) */
    };
    put_prog(gb, 0x0100u, prog, sizeof(prog));
    gb->cpu.a = 0x10u;
    gb->mmu.ie_reg = GB_IF_VBLANK;
    gb->mmu.if_reg = GB_IF_VBLANK;
    gb_step(gb); /* DI */
    gb_step(gb); /* HALT */
    TEST_ASSERT(!gb->cpu.halted);
    TEST_ASSERT(gb->cpu.halt_bug);
    gb_step(gb); /* INC A (PC stays at 0x0102) */
    TEST_ASSERT_EQ_U32(gb->cpu.a, 0x11u);
    TEST_ASSERT_EQ_U32(gb->cpu.pc, 0x0102u);
    gb_step(gb); /* INC A again */
    TEST_ASSERT_EQ_U32(gb->cpu.a, 0x12u);
    TEST_ASSERT_EQ_U32(gb->cpu.pc, 0x0103u);
    gb_destroy(gb);
    return 0;
}

static int test_cpu_ei_delay_and_di(void) {
    Gb *gb = test_make_gb(0x00, 0x00, 0x8000u);
    const uint8_t prog[] = {
        0xFB, /* EI */
        0x00, /* NOP (IRQ must NOT fire before this) */
        0x00, /* NOP (IRQ MUST fire before this) */
    };
    put_prog(gb, 0x0100u, prog, sizeof(prog));
    gb->mmu.ie_reg = GB_IF_TIMER;
    gb->mmu.if_reg = GB_IF_TIMER;
    gb_step(gb); /* EI */
    TEST_ASSERT_EQ_U32(gb->cpu.pc, 0x0101u);
    gb_step(gb); /* NOP executes before IRQ */
    TEST_ASSERT_EQ_U32(gb->cpu.pc, 0x0102u);
    TEST_ASSERT_EQ_U32(gb_step(gb), 20u); /* Interrupt dispatch = 20 T-cycles */
    TEST_ASSERT_EQ_U32(gb->cpu.pc, 0x0050u); /* Timer vector */
    TEST_ASSERT_EQ_U32(gb->mmu.if_reg & GB_IF_TIMER, 0u);

    /* EI; DI must suppress interrupt */
    gb_reset(gb);
    const uint8_t prog2[] = {
        0xFB, /* EI */
        0xF3, /* DI */
        0x00, /* NOP */
    };
    put_prog(gb, 0x0100u, prog2, sizeof(prog2));
    gb->mmu.ie_reg = GB_IF_TIMER;
    gb->mmu.if_reg = GB_IF_TIMER;
    gb_step(gb);
    gb_step(gb);
    gb_step(gb);
    TEST_ASSERT_EQ_U32(gb->cpu.pc, 0x0103u);
    TEST_ASSERT_EQ_U32(gb->mmu.if_reg & GB_IF_TIMER, GB_IF_TIMER);
    gb_destroy(gb);
    return 0;
}

static int test_cpu_ie_push_cancel(void) {
    Gb *gb = test_make_gb(0x00, 0x00, 0x8000u);
    /* Set SP=0x0000 so pushing PC high byte writes to 0xFFFF (IE), cancelling IRQ! */
    gb->cpu.sp = 0x0000u;
    gb->cpu.pc = 0x0010u; /* High byte 0x00 clears IE! */
    gb->cpu.ime = true;
    gb->mmu.ie_reg = GB_IF_VBLANK;
    gb->mmu.if_reg = GB_IF_VBLANK;
    TEST_ASSERT_EQ_U32(gb_step(gb), 20u);
    TEST_ASSERT_EQ_U32(gb->cpu.pc, 0x0000u); /* Cancelled dispatch jumps to 0x0000 */
    TEST_ASSERT_EQ_U32(gb->mmu.if_reg & GB_IF_VBLANK, GB_IF_VBLANK); /* IF not cleared */
    gb_destroy(gb);
    return 0;
}

static int test_cpu_cb_ops(void) {
    Gb *gb = test_make_gb(0x00, 0x00, 0x8000u);
    const uint8_t prog[] = {
        0x3E, 0xA5,       /* LD A, 0xA5 */
        0xCB, 0x37,       /* SWAP A -> 0x5A */
        0xCB, 0x47,       /* BIT 0, A -> Z=1 */
        0xCB, 0xC7,       /* SET 0, A -> 0x5B */
        0xCB, 0xBF,       /* RES 7, A -> 0x5B */
        0xCB, 0x87,       /* RES 0, A -> 0x5A */
        0xCB, 0x3F,       /* SRL A -> 0x2D, C=0 */
    };
    put_prog(gb, 0x0100u, prog, sizeof(prog));
    gb_step(gb); gb_step(gb);
    TEST_ASSERT_EQ_U32(gb->cpu.a, 0x5Au);
    gb_step(gb);
    TEST_ASSERT((gb->cpu.f & GB_FLAG_Z) != 0u);
    gb_step(gb);
    TEST_ASSERT_EQ_U32(gb->cpu.a, 0x5Bu);
    gb_step(gb); gb_step(gb);
    TEST_ASSERT_EQ_U32(gb->cpu.a, 0x5Au);
    gb_step(gb);
    TEST_ASSERT_EQ_U32(gb->cpu.a, 0x2Du);
    TEST_ASSERT((gb->cpu.f & GB_FLAG_C) == 0u);
    gb_destroy(gb);
    return 0;
}

int run_cpu_tests(void) {
    RUN_TEST(test_cpu_reset_state);
    RUN_TEST(test_cpu_daa);
    RUN_TEST(test_cpu_add_sp_e_flags);
    RUN_TEST(test_cpu_halt_bug);
    RUN_TEST(test_cpu_ei_delay_and_di);
    RUN_TEST(test_cpu_ie_push_cancel);
    RUN_TEST(test_cpu_cb_ops);
    return 0;
}
