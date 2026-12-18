#include "test_framework.h"

typedef struct AudioCount {
    size_t frames;
    bool nonzero;
} AudioCount;

static void on_audio(void *ud, const float *lr, size_t frames) {
    AudioCount *ac = (AudioCount *)ud;
    ac->frames += frames;
    for (size_t i = 0; i < frames * 2u; ++i) {
        if (lr[i] != 0.0f) {
            ac->nonzero = true;
            break;
        }
    }
}

static int test_apu_power_off_and_audio_output(void) {
    Gb *gb = test_make_gb(0x00, 0x00, 0x8000u);
    AudioCount ac = {0u, false};
    gb_set_audio_callback(gb, on_audio, &ac);

    /* Power on, write wave RAM, set length counter, trigger CH1 square wave */
    gb_mem_write_raw(gb, 0xFF26u, 0x80u);
    gb_mem_write_raw(gb, 0xFF30u, 0xABu);
    gb_mem_write_raw(gb, 0xFF11u, 0x80u | 0x10u); /* 50% duty, len = 64-16 = 48 */
    gb_mem_write_raw(gb, 0xFF12u, 0xF0u);         /* Max vol, no env */
    gb_mem_write_raw(gb, 0xFF13u, 0x00u);
    gb_mem_write_raw(gb, 0xFF14u, 0x87u);         /* Trigger CH1 */
    gb_mem_write_raw(gb, 0xFF24u, 0x77u);
    gb_mem_write_raw(gb, 0xFF25u, 0x11u);

    TEST_ASSERT((gb_mem_read_raw(gb, 0xFF26u) & 0x01u) != 0u);

    /* Run 1 frame -> should produce ~800 stereo frames (70224 * 48000 / 4194304 = 803) */
    for (uint32_t m = 0; m < GB_FRAME_DOTS / 4u; ++m) {
        gb_tick_mcycle(gb);
    }
    TEST_ASSERT(ac.frames >= 512u);
    TEST_ASSERT(ac.nonzero);

    /* Power off preserves wave RAM and length counter on DMG */
    uint16_t len_before = gb->apu.ch1.length_counter;
    gb_mem_write_raw(gb, 0xFF26u, 0x00u);
    TEST_ASSERT_EQ_U32(gb_mem_read_raw(gb, 0xFF26u), 0x70u);
    TEST_ASSERT_EQ_U32(gb_mem_read_raw(gb, 0xFF30u), 0xABu);
    TEST_ASSERT_EQ_U32(gb->apu.ch1.length_counter, len_before);
    gb_destroy(gb);
    return 0;
}

static int test_apu_sweep_overflow(void) {
    Gb *gb = test_make_gb(0x00, 0x00, 0x8000u);
    gb_mem_write_raw(gb, 0xFF26u, 0x80u);
    gb_mem_write_raw(gb, 0xFF10u, 0x11u); /* period=1, add, shift=1 */
    gb_mem_write_raw(gb, 0xFF12u, 0xF0u);
    gb_mem_write_raw(gb, 0xFF13u, 0xFFu);
    gb_mem_write_raw(gb, 0xFF14u, 0x87u); /* freq=2047, trigger -> overflow disables CH1! */
    TEST_ASSERT_EQ_U32(gb_mem_read_raw(gb, 0xFF26u) & 0x01u, 0u);
    gb_destroy(gb);
    return 0;
}

int run_apu_tests(void) {
    RUN_TEST(test_apu_power_off_and_audio_output);
    RUN_TEST(test_apu_sweep_overflow);
    return 0;
}
