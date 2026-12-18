#ifndef DMGCORE_CART_H
#define DMGCORE_CART_H

#include "gb_types.h"

typedef enum GbMbcType {
    GB_MBC_NONE = 0,
    GB_MBC_MBC1 = 1,
    GB_MBC_MBC2 = 2,
    GB_MBC_MBC3 = 3,
    GB_MBC_MBC5 = 5
} GbMbcType;

typedef struct GbRtc {
    uint8_t sec;       /* 0x08: 0..59 */
    uint8_t min;       /* 0x09: 0..59 */
    uint8_t hour;      /* 0x0A: 0..23 */
    uint8_t day_low;   /* 0x0B: lower 8 bits of day counter */
    uint8_t day_high;  /* 0x0C: bit 0=day MSB, bit 6=halt, bit 7=day carry */

    uint8_t latch_sec;
    uint8_t latch_min;
    uint8_t latch_hour;
    uint8_t latch_day_low;
    uint8_t latch_day_high;

    uint8_t latch_state; /* Tracks 0x00 -> 0x01 write sequence */
    int64_t last_time;   /* Unix timestamp (seconds) of last advance */
} GbRtc;

typedef struct GbCart {
    uint8_t *rom;
    size_t rom_size;
    size_t rom_banks;

    uint8_t *ram;
    size_t ram_size;
    size_t ram_banks;

    GbMbcType mbc_type;
    bool has_ram;
    bool has_battery;
    bool has_rtc;
    bool has_rumble;
    bool is_mbc1m;

    char title[17];
    uint8_t cart_type;
    uint8_t cgb_flag;
    uint8_t sgb_flag;
    uint8_t header_checksum;
    bool header_checksum_ok;
    uint32_t rom_crc32;

    /* MBC runtime registers */
    bool ram_enabled;
    uint16_t rom_bank;    /* Low bank register (5-bit MBC1, 4-bit MBC2, 7-bit MBC3, 9-bit MBC5) */
    uint8_t ram_bank;     /* Also high 2 bits on MBC1, or RTC reg select (0x08..0x0C) on MBC3 */
    uint8_t banking_mode; /* MBC1 mode 0 (ROM) or 1 (RAM/advanced) */
    bool rumble_on;       /* MBC5 rumble bit */

    GbRtc rtc;
    bool ram_dirty;

    GbClockCallback clock_cb;
    void *clock_userdata;
} GbCart;

GbResult gb_cart_load_memory(GbCart *cart, const uint8_t *data, size_t size);
GbResult gb_cart_load_file(GbCart *cart, const char *path);
void gb_cart_destroy(GbCart *cart);
void gb_cart_reset(GbCart *cart);

void gb_cart_set_clock_callback(GbCart *cart, GbClockCallback cb, void *userdata);
void gb_cart_rtc_advance(GbCart *cart, int64_t now_seconds);

uint8_t gb_mbc_read_rom(GbCart *cart, uint16_t addr);
void gb_mbc_write_rom(GbCart *cart, uint16_t addr, uint8_t value);
uint8_t gb_mbc_read_ram(GbCart *cart, uint16_t addr);
void gb_mbc_write_ram(GbCart *cart, uint16_t addr, uint8_t value);

GbResult gb_cart_save_battery(GbCart *cart, const char *sav_path);
GbResult gb_cart_load_battery(GbCart *cart, const char *sav_path);

const char *gb_cart_mbc_name(const GbCart *cart);

#endif /* DMGCORE_CART_H */
