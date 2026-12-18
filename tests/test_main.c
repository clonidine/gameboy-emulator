#include "test_framework.h"

int g_tests_run = 0;
int g_tests_failed = 0;

int main(void) {
    printf("=== DMGCore Unit & Integration Tests ===\n");
    run_cpu_tests();
    run_mmu_tests();
    run_timer_tests();
    run_ppu_tests();
    run_apu_tests();
    run_mbc_tests();
    run_savestate_tests();
    printf("=== Summary: %d tests run, %d failed ===\n", g_tests_run, g_tests_failed);
    return g_tests_failed == 0 ? 0 : 1;
}
