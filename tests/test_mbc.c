#include "test_framework.h"

static int64_t g_fake_time = 1700000000;
static int64_t fake_clock(void *ud) {
    (void)ud;
    return g_fake_time;
}

static int test_mbc1_banking_and_quirk(void) {
    /* 1 MiB (64 banks) non-multicart ROM */
    size_t rom_size = 64u * 0x4000u;
    Gb *gb = test_make_gb(0x03u, 0x03u, rom_size); /* MBC1+RAM+BATTERY, 32 KiB RAM */
    for (size_t b = 0; b < 64u; ++b) {
        gb->cart.rom[b * 0x4000u] = (uint8_t)b;
    }
    TEST_ASSERT(!gb->cart.is_mbc1m);
    /* Bank 0 in switchable slot remaps to bank 1 */
    gb_mbc_write_rom(&gb->cart, 0x2000u, 0x00u);
    TEST_ASSERT_EQ_U32(gb_mbc_read_rom(&gb->cart, 0x4000u), 1u);
    /* Bank 0x20 remaps to 0x21 */
    gb_mbc_write_rom(&gb->cart, 0x4000u, 0x01u);
    gb_mbc_write_rom(&gb->cart, 0x2000u, 0x00u);
    TEST_ASSERT_EQ_U32(gb_mbc_read_rom(&gb->cart, 0x4000u), 0x21u);
    /* Mode 1 maps bank 0x20 into 0x0000..0x3FFF */
    gb_mbc_write_rom(&gb->cart, 0x6000u, 0x01u);
    TEST_ASSERT_EQ_U32(gb_mbc_read_rom(&gb->cart, 0x0000u), 0x20u);

    /* RAM enable & banking */
    gb_mbc_write_rom(&gb->cart, 0x0000u, 0x0Au);
    gb_mbc_write_ram(&gb->cart, 0xA000u, 0x77u);
    TEST_ASSERT_EQ_U32(gb_mbc_read_ram(&gb->cart, 0xA000u), 0x77u);
    gb_mbc_write_rom(&gb->cart, 0x0000u, 0x00u);
    TEST_ASSERT_EQ_U32(gb_mbc_read_ram(&gb->cart, 0xA000u), 0xFFu);
    gb_destroy(gb);
    return 0;
}

static int test_mbc2_ram_and_decode(void) {
    Gb *gb = test_make_gb(0x06u, 0x00u, 16u * 0x4000u); /* MBC2+BATTERY */
    for (size_t b = 0; b < 16u; ++b) {
        gb->cart.rom[b * 0x4000u] = (uint8_t)b;
    }
    /* Bit 8 == 0 -> RAM enable */
    gb_mbc_write_rom(&gb->cart, 0x0000u, 0x0Au);
    /* Bit 8 == 1 -> ROM bank select */
    gb_mbc_write_rom(&gb->cart, 0x0100u, 0x05u);
    TEST_ASSERT_EQ_U32(gb_mbc_read_rom(&gb->cart, 0x4000u), 5u);
    /* 4-bit RAM with upper nibble forced to 0xF */
    gb_mbc_write_ram(&gb->cart, 0xA001u, 0x3Cu);
    TEST_ASSERT_EQ_U32(gb_mbc_read_ram(&gb->cart, 0xA201u), 0xFCu);
    gb_destroy(gb);
    return 0;
}

static int test_mbc3_rtc_and_battery(void) {
    g_fake_time = 1700000000;
    Gb *gb = test_make_gb(0x10u, 0x03u, 8u * 0x4000u); /* MBC3+TIMER+RAM+BATTERY */
    gb_set_clock_callback(gb, fake_clock, NULL);

    gb_mbc_write_rom(&gb->cart, 0x0000u, 0x0Au); /* Enable RAM/RTC */
    gb_mbc_write_rom(&gb->cart, 0x4000u, 0x08u); /* Select RTC sec */
    gb_mbc_write_ram(&gb->cart, 0xA000u, 55u);
    gb_mbc_write_rom(&gb->cart, 0x4000u, 0x09u); /* Select RTC min */
    gb_mbc_write_ram(&gb->cart, 0xA000u, 59u);
    gb_mbc_write_rom(&gb->cart, 0x4000u, 0x0Au); /* Select RTC hour */
    gb_mbc_write_ram(&gb->cart, 0xA000u, 23u);

    /* Advance 10 seconds -> rolls over to day 1, 00:00:05 */
    g_fake_time += 10;
    gb_mbc_write_rom(&gb->cart, 0x6000u, 0x00u);
    gb_mbc_write_rom(&gb->cart, 0x6000u, 0x01u);
    gb_mbc_write_rom(&gb->cart, 0x4000u, 0x08u);
    TEST_ASSERT_EQ_U32(gb_mbc_read_ram(&gb->cart, 0xA000u), 5u);
    gb_mbc_write_rom(&gb->cart, 0x4000u, 0x09u);
    TEST_ASSERT_EQ_U32(gb_mbc_read_ram(&gb->cart, 0xA000u), 0u);
    gb_mbc_write_rom(&gb->cart, 0x4000u, 0x0Au);
    TEST_ASSERT_EQ_U32(gb_mbc_read_ram(&gb->cart, 0xA000u), 0u);
    gb_mbc_write_rom(&gb->cart, 0x4000u, 0x0Bu);
    TEST_ASSERT_EQ_U32(gb_mbc_read_ram(&gb->cart, 0xA000u), 1u);

    /* Save battery and reload into fresh instance */
    const char *sav = "dmgcore_test_mbc3.sav";
    gb_mbc_write_rom(&gb->cart, 0x4000u, 0x00u);
    gb_mbc_write_ram(&gb->cart, 0xA100u, 0x99u);
    TEST_ASSERT_EQ_U32(gb_save_battery(gb, sav), GB_OK);
    gb_destroy(gb);

    g_fake_time += 65; /* 1m 5s elapsed while powered off */
    Gb *gb2 = test_make_gb(0x10u, 0x03u, 8u * 0x4000u);
    gb_set_clock_callback(gb2, fake_clock, NULL);
    TEST_ASSERT_EQ_U32(gb_load_battery(gb2, sav), GB_OK);
    remove(sav);

    gb_mbc_write_rom(&gb2->cart, 0x0000u, 0x0Au);
    gb_mbc_write_rom(&gb2->cart, 0x4000u, 0x00u);
    TEST_ASSERT_EQ_U32(gb_mbc_read_ram(&gb2->cart, 0xA100u), 0x99u);

    gb_mbc_write_rom(&gb2->cart, 0x6000u, 0x00u);
    gb_mbc_write_rom(&gb2->cart, 0x6000u, 0x01u);
    gb_mbc_write_rom(&gb2->cart, 0x4000u, 0x08u);
    TEST_ASSERT_EQ_U32(gb_mbc_read_ram(&gb2->cart, 0xA000u), 10u);
    gb_mbc_write_rom(&gb2->cart, 0x4000u, 0x09u);
    TEST_ASSERT_EQ_U32(gb_mbc_read_ram(&gb2->cart, 0xA000u), 1u);
    gb_destroy(gb2);
    return 0;
}

static int test_mbc5_9bit_and_bank0(void) {
    /* 320 banks (> 256) to exercise bit 8 */
    size_t rom_size = 320u * 0x4000u;
    Gb *gb = test_make_gb(0x1Eu, 0x03u, rom_size); /* MBC5+RUMBLE+RAM+BATTERY */
    for (size_t b = 0; b < 320u; ++b) {
        gb->cart.rom[b * 0x4000u] = (uint8_t)(b & 0xFFu);
        gb->cart.rom[b * 0x4000u + 1u] = (uint8_t)(b >> 8);
    }
    /* Bank 0 IS selectable at 0x4000 on MBC5 */
    gb_mbc_write_rom(&gb->cart, 0x2000u, 0x00u);
    gb_mbc_write_rom(&gb->cart, 0x3000u, 0x00u);
    TEST_ASSERT_EQ_U32(gb_mbc_read_rom(&gb->cart, 0x4000u), 0u);
    TEST_ASSERT_EQ_U32(gb_mbc_read_rom(&gb->cart, 0x4001u), 0u);
    /* Bank 0x123 (291) */
    gb_mbc_write_rom(&gb->cart, 0x2000u, 0x23u);
    gb_mbc_write_rom(&gb->cart, 0x3000u, 0x01u);
    TEST_ASSERT_EQ_U32(gb_mbc_read_rom(&gb->cart, 0x4000u), 0x23u);
    TEST_ASSERT_EQ_U32(gb_mbc_read_rom(&gb->cart, 0x4001u), 0x01u);
    /* Rumble bit 3 */
    gb_mbc_write_rom(&gb->cart, 0x4000u, 0x0Au);
    TEST_ASSERT(gb->cart.rumble_on);
    TEST_ASSERT_EQ_U32(gb->cart.ram_bank, 2u);
    gb_destroy(gb);
    return 0;
}

int run_mbc_tests(void) {
    RUN_TEST(test_mbc1_banking_and_quirk);
    RUN_TEST(test_mbc2_ram_and_decode);
    RUN_TEST(test_mbc3_rtc_and_battery);
    RUN_TEST(test_mbc5_9bit_and_bank0);
    return 0;
}
