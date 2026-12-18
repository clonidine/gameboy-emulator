#ifndef DMGCORE_TEST_FRAMEWORK_H
#define DMGCORE_TEST_FRAMEWORK_H

#include "gb.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int g_tests_run;
extern int g_tests_failed;

#define TEST_ASSERT(cond)                                                                          \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #cond);                    \
            g_tests_failed++;                                                                      \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

#define TEST_ASSERT_EQ_U32(actual, expected)                                                       \
    do {                                                                                           \
        uint32_t _a = (uint32_t)(actual);                                                          \
        uint32_t _e = (uint32_t)(expected);                                                        \
        if (_a != _e) {                                                                            \
            fprintf(stderr, "  FAIL [%s:%d]: %s == 0x%X, expected 0x%X\n", __FILE__, __LINE__,     \
                    #actual, _a, _e);                                                              \
            g_tests_failed++;                                                                      \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

#define RUN_TEST(fn)                                                                               \
    do {                                                                                           \
        g_tests_run++;                                                                             \
        if (fn() == 0) {                                                                           \
            printf("  PASS %s\n", #fn);                                                            \
        }                                                                                          \
    } while (0)

/* Helper: allocate a valid 32 KiB+ synthetic DMG test ROM */
static inline Gb *test_make_gb(uint8_t cart_type, uint8_t ram_code, size_t rom_size) {
    if (rom_size < 0x8000u) {
        rom_size = 0x8000u;
    }
    uint8_t *rom = (uint8_t *)calloc(rom_size, 1);
    if (!rom) {
        return NULL;
    }
    memcpy(rom + 0x0134u, "DMGTEST", 7u);
    rom[0x0147u] = cart_type;
    rom[0x0149u] = ram_code;
    uint8_t chk = 0u;
    for (uint16_t a = 0x0134u; a <= 0x014Cu; ++a) {
        chk = (uint8_t)(chk - rom[a] - 1u);
    }
    rom[0x014Du] = chk;

    Gb *gb = gb_create();
    if (!gb) {
        free(rom);
        return NULL;
    }
    if (gb_load_rom_memory(gb, rom, rom_size) != GB_OK) {
        free(rom);
        gb_destroy(gb);
        return NULL;
    }
    free(rom);
    return gb;
}

int run_cpu_tests(void);
int run_mmu_tests(void);
int run_timer_tests(void);
int run_ppu_tests(void);
int run_apu_tests(void);
int run_mbc_tests(void);
int run_savestate_tests(void);

#endif /* DMGCORE_TEST_FRAMEWORK_H */
