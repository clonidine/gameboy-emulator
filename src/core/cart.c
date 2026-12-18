#include "cart.h"
#include "crc32.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

static uint32_t read_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static uint64_t read_le64(const uint8_t *p) {
    return (uint64_t)read_le32(p) | ((uint64_t)read_le32(p + 4) << 32);
}

static void write_le32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static void write_le64(uint8_t *p, uint64_t v) {
    write_le32(p, (uint32_t)(v & 0xFFFFFFFFu));
    write_le32(p + 4, (uint32_t)(v >> 32));
}

static int64_t cart_now_seconds(const GbCart *cart) {
    if (cart->clock_cb) {
        return cart->clock_cb(cart->clock_userdata);
    }
    return (int64_t)time(NULL);
}

static size_t decode_ram_size(uint8_t code) {
    switch (code) {
    case 0x00: return 0;
    case 0x01: return 2 * 1024;    /* Unofficial 2 KB */
    case 0x02: return 8 * 1024;    /* 1 bank */
    case 0x03: return 32 * 1024;   /* 4 banks */
    case 0x04: return 128 * 1024;  /* 16 banks */
    case 0x05: return 64 * 1024;   /* 8 banks */
    default:   return 0;
    }
}

static bool detect_mbc1m(const uint8_t *rom, size_t rom_size) {
    /* MBC1M multicarts are 1 MiB (64 x 16 KiB banks) with repeated valid logo */
    if (rom_size != 64u * 0x4000u) {
        return false;
    }
    const uint8_t *logo0 = rom + 0x0104;
    bool has_data = false;
    for (size_t i = 0; i < 0x30u; ++i) {
        if (logo0[i] != 0x00u && logo0[i] != 0xFFu) {
            has_data = true;
            break;
        }
    }
    if (!has_data) {
        return false;
    }
    int matches = 0;
    static const size_t test_banks[3] = {0x10u, 0x20u, 0x30u};
    for (int i = 0; i < 3; ++i) {
        const uint8_t *logo_n = rom + test_banks[i] * 0x4000u + 0x0104u;
        if (memcmp(logo0, logo_n, 0x30) == 0) {
            matches++;
        }
    }
    return matches >= 2;
}

static GbResult parse_header(GbCart *cart) {
    if (cart->rom_size < 0x0150u) {
        return GB_ERR_INVALID_ROM;
    }

    /* Extract ASCII title */
    size_t title_len = 0;
    for (size_t i = 0; i < 16; ++i) {
        uint8_t ch = cart->rom[0x0134u + i];
        if (ch == 0) {
            break;
        }
        /* Stop before CGB flag byte if used as 15-char title */
        if (i == 15 && (ch == 0x80u || ch == 0xC0u)) {
            break;
        }
        cart->title[title_len++] = (ch >= 0x20u && ch <= 0x7Eu) ? (char)ch : '?';
    }
    cart->title[title_len] = '\0';

    cart->cgb_flag = cart->rom[0x0143u];
    cart->sgb_flag = cart->rom[0x0146u];
    cart->cart_type = cart->rom[0x0147u];
    uint8_t ram_code = cart->rom[0x0149u];

    /* Header checksum over 0x0134..0x014C */
    uint8_t chk = 0;
    for (uint16_t a = 0x0134u; a <= 0x014Cu; ++a) {
        chk = (uint8_t)(chk - cart->rom[a] - 1u);
    }
    cart->header_checksum = cart->rom[0x014Du];
    cart->header_checksum_ok = (chk == cart->header_checksum);
    cart->rom_crc32 = gb_crc32(cart->rom, cart->rom_size);

    /* Pad/count 16 KiB ROM banks */
    cart->rom_banks = (cart->rom_size + 0x3FFFu) / 0x4000u;
    if (cart->rom_banks < 2) {
        cart->rom_banks = 2;
    }

    cart->mbc_type = GB_MBC_NONE;
    cart->has_ram = false;
    cart->has_battery = false;
    cart->has_rtc = false;
    cart->has_rumble = false;
    cart->is_mbc1m = false;

    switch (cart->cart_type) {
    case 0x00: break;
    case 0x08: cart->has_ram = true; break;
    case 0x09: cart->has_ram = true; cart->has_battery = true; break;

    case 0x01: cart->mbc_type = GB_MBC_MBC1; break;
    case 0x02: cart->mbc_type = GB_MBC_MBC1; cart->has_ram = true; break;
    case 0x03: cart->mbc_type = GB_MBC_MBC1; cart->has_ram = true; cart->has_battery = true; break;

    case 0x05: cart->mbc_type = GB_MBC_MBC2; cart->has_ram = true; break;
    case 0x06: cart->mbc_type = GB_MBC_MBC2; cart->has_ram = true; cart->has_battery = true; break;

    case 0x0F:
        cart->mbc_type = GB_MBC_MBC3;
        cart->has_rtc = true;
        cart->has_battery = true;
        break;
    case 0x10:
        cart->mbc_type = GB_MBC_MBC3;
        cart->has_rtc = true;
        cart->has_ram = true;
        cart->has_battery = true;
        break;
    case 0x11: cart->mbc_type = GB_MBC_MBC3; break;
    case 0x12: cart->mbc_type = GB_MBC_MBC3; cart->has_ram = true; break;
    case 0x13: cart->mbc_type = GB_MBC_MBC3; cart->has_ram = true; cart->has_battery = true; break;

    case 0x19: cart->mbc_type = GB_MBC_MBC5; break;
    case 0x1A: cart->mbc_type = GB_MBC_MBC5; cart->has_ram = true; break;
    case 0x1B: cart->mbc_type = GB_MBC_MBC5; cart->has_ram = true; cart->has_battery = true; break;
    case 0x1C: cart->mbc_type = GB_MBC_MBC5; cart->has_rumble = true; break;
    case 0x1D: cart->mbc_type = GB_MBC_MBC5; cart->has_rumble = true; cart->has_ram = true; break;
    case 0x1E:
        cart->mbc_type = GB_MBC_MBC5;
        cart->has_rumble = true;
        cart->has_ram = true;
        cart->has_battery = true;
        break;

    default:
        return GB_ERR_UNSUPPORTED_MBC;
    }

    if (cart->mbc_type == GB_MBC_MBC1) {
        cart->is_mbc1m = detect_mbc1m(cart->rom, cart->rom_size);
    }

    if (cart->mbc_type == GB_MBC_MBC2) {
        cart->ram_size = 512u;
        cart->ram_banks = 1u;
    } else if (cart->has_ram) {
        cart->ram_size = decode_ram_size(ram_code);
        cart->ram_banks = cart->ram_size > 0 ? (cart->ram_size + 0x1FFFu) / 0x2000u : 0;
    } else {
        cart->ram_size = 0;
        cart->ram_banks = 0;
    }

    if (cart->ram_size > 0) {
        cart->ram = (uint8_t *)calloc(cart->ram_size, 1);
        if (!cart->ram) {
            return GB_ERR_NOMEM;
        }
        if (cart->mbc_type == GB_MBC_MBC2) {
            memset(cart->ram, 0x0Fu, cart->ram_size);
        }
    }

    return GB_OK;
}

GbResult gb_cart_load_memory(GbCart *cart, const uint8_t *data, size_t size) {
    if (!cart || !data) {
        return GB_ERR_NULL;
    }
    if (size < 0x0150u || size > 16u * 1024u * 1024u) {
        return GB_ERR_INVALID_ROM;
    }

    gb_cart_destroy(cart);

    /* Ensure at least 32 KiB allocation so bank 0/1 reads stay in bounds */
    size_t alloc_size = size < 0x8000u ? 0x8000u : size;
    /* Round up to 16 KiB bank boundary */
    size_t remainder = alloc_size % 0x4000u;
    if (remainder != 0) {
        alloc_size += (0x4000u - remainder);
    }

    cart->rom = (uint8_t *)malloc(alloc_size);
    if (!cart->rom) {
        return GB_ERR_NOMEM;
    }
    memset(cart->rom, 0xFF, alloc_size);
    memcpy(cart->rom, data, size);
    cart->rom_size = alloc_size;

    GbResult res = parse_header(cart);
    if (res != GB_OK) {
        gb_cart_destroy(cart);
        return res;
    }

    gb_cart_reset(cart);
    cart->rtc.last_time = cart_now_seconds(cart);
    return GB_OK;
}

GbResult gb_cart_load_file(GbCart *cart, const char *path) {
    if (!cart || !path) {
        return GB_ERR_NULL;
    }
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        return GB_ERR_IO;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return GB_ERR_IO;
    }
    long len = ftell(fp);
    if (len <= 0 || len > 16L * 1024L * 1024L) {
        fclose(fp);
        return GB_ERR_INVALID_ROM;
    }
    if (fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return GB_ERR_IO;
    }

    uint8_t *buf = (uint8_t *)malloc((size_t)len);
    if (!buf) {
        fclose(fp);
        return GB_ERR_NOMEM;
    }

    size_t nread = fread(buf, 1, (size_t)len, fp);
    fclose(fp);
    if (nread != (size_t)len) {
        free(buf);
        return GB_ERR_IO;
    }

    GbResult res = gb_cart_load_memory(cart, buf, (size_t)len);
    free(buf);
    return res;
}

void gb_cart_destroy(GbCart *cart) {
    if (!cart) {
        return;
    }
    GbClockCallback saved_cb = cart->clock_cb;
    void *saved_ud = cart->clock_userdata;
    free(cart->rom);
    free(cart->ram);
    memset(cart, 0, sizeof(*cart));
    cart->clock_cb = saved_cb;
    cart->clock_userdata = saved_ud;
}

void gb_cart_reset(GbCart *cart) {
    if (!cart) {
        return;
    }
    cart->ram_enabled = false;
    cart->rom_bank = 1u;
    cart->ram_bank = 0u;
    cart->banking_mode = 0u;
    cart->rumble_on = false;
    cart->rtc.latch_state = 0u;
}

void gb_cart_set_clock_callback(GbCart *cart, GbClockCallback cb, void *userdata) {
    if (!cart) {
        return;
    }
    cart->clock_cb = cb;
    cart->clock_userdata = userdata;
    cart->rtc.last_time = cart_now_seconds(cart);
}

void gb_cart_rtc_advance(GbCart *cart, int64_t now_seconds) {
    if (!cart || !cart->has_rtc) {
        return;
    }
    GbRtc *rtc = &cart->rtc;
    if (rtc->last_time == 0) {
        rtc->last_time = now_seconds;
        return;
    }
    if (now_seconds <= rtc->last_time) {
        return;
    }
    /* Bit 6 of day_high halts the RTC */
    if (rtc->day_high & 0x40u) {
        rtc->last_time = now_seconds;
        return;
    }

    int64_t delta = now_seconds - rtc->last_time;
    rtc->last_time = now_seconds;

    /* Advance second-by-second for exact wrap semantics (fast-forward full days first) */
    int64_t sec_total = (int64_t)rtc->sec + delta;
    int64_t add_min = 0;
    if (rtc->sec >= 60) {
        /* Preserve out-of-range hardware value until it rolls over from 63 */
        int64_t to_64 = 64 - (int64_t)rtc->sec;
        if (delta < to_64) {
            rtc->sec = (uint8_t)(rtc->sec + delta);
            return;
        }
        delta -= to_64;
        rtc->sec = 0;
        sec_total = delta;
    }
    add_min = sec_total / 60;
    rtc->sec = (uint8_t)(sec_total % 60);

    if (add_min == 0) {
        return;
    }
    int64_t min_total = (int64_t)rtc->min + add_min;
    int64_t add_hour = 0;
    if (rtc->min >= 60) {
        int64_t to_64 = 64 - (int64_t)rtc->min;
        if (add_min < to_64) {
            rtc->min = (uint8_t)(rtc->min + add_min);
            return;
        }
        add_min -= to_64;
        rtc->min = 0;
        min_total = add_min;
    }
    add_hour = min_total / 60;
    rtc->min = (uint8_t)(min_total % 60);

    if (add_hour == 0) {
        return;
    }
    int64_t hour_total = (int64_t)rtc->hour + add_hour;
    int64_t add_day = 0;
    if (rtc->hour >= 24) {
        int64_t to_32 = 32 - (int64_t)rtc->hour;
        if (add_hour < to_32) {
            rtc->hour = (uint8_t)(rtc->hour + add_hour);
            return;
        }
        add_hour -= to_32;
        rtc->hour = 0;
        hour_total = add_hour;
    }
    add_day = hour_total / 24;
    rtc->hour = (uint8_t)(hour_total % 24);

    if (add_day == 0) {
        return;
    }
    uint64_t days = (uint64_t)rtc->day_low | (((uint64_t)rtc->day_high & 1u) << 8);
    days += (uint64_t)add_day;
    if (days >= 512u) {
        rtc->day_high |= 0x80u; /* Set day carry flag */
        days %= 512u;
    }
    rtc->day_low = (uint8_t)(days & 0xFFu);
    rtc->day_high = (uint8_t)((rtc->day_high & 0xFEu) | ((days >> 8) & 1u));
}

GbResult gb_cart_save_battery(GbCart *cart, const char *sav_path) {
    if (!cart || !sav_path) {
        return GB_ERR_NULL;
    }
    if (!cart->has_battery) {
        return GB_OK;
    }
    if (cart->ram_size == 0 && !cart->has_rtc) {
        return GB_OK;
    }

    size_t path_len = strlen(sav_path);
    char *tmp_path = (char *)malloc(path_len + 5u);
    if (!tmp_path) {
        return GB_ERR_NOMEM;
    }
    snprintf(tmp_path, path_len + 5u, "%s.tmp", sav_path);

    FILE *fp = fopen(tmp_path, "wb");
    if (!fp) {
        free(tmp_path);
        return GB_ERR_IO;
    }

    bool ok = true;
    if (cart->ram && cart->ram_size > 0) {
        ok = (fwrite(cart->ram, 1, cart->ram_size, fp) == cart->ram_size);
    }

    if (ok && cart->has_rtc) {
        gb_cart_rtc_advance(cart, cart_now_seconds(cart));
        uint8_t rtc_buf[48];
        memset(rtc_buf, 0, sizeof(rtc_buf));
        write_le32(rtc_buf + 0, cart->rtc.sec);
        write_le32(rtc_buf + 4, cart->rtc.min);
        write_le32(rtc_buf + 8, cart->rtc.hour);
        write_le32(rtc_buf + 12, cart->rtc.day_low);
        write_le32(rtc_buf + 16, cart->rtc.day_high);
        write_le32(rtc_buf + 20, cart->rtc.latch_sec);
        write_le32(rtc_buf + 24, cart->rtc.latch_min);
        write_le32(rtc_buf + 28, cart->rtc.latch_hour);
        write_le32(rtc_buf + 32, cart->rtc.latch_day_low);
        write_le32(rtc_buf + 36, cart->rtc.latch_day_high);
        write_le64(rtc_buf + 40, (uint64_t)cart->rtc.last_time);
        ok = (fwrite(rtc_buf, 1, sizeof(rtc_buf), fp) == sizeof(rtc_buf));
    }

    if (ok && fflush(fp) != 0) {
        ok = false;
    }
    if (fclose(fp) != 0) {
        ok = false;
    }

    if (!ok) {
        remove(tmp_path);
        free(tmp_path);
        return GB_ERR_IO;
    }

#ifdef _WIN32
    if (!MoveFileExA(tmp_path, sav_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        remove(tmp_path);
        free(tmp_path);
        return GB_ERR_IO;
    }
#else
    if (rename(tmp_path, sav_path) != 0) {
        remove(tmp_path);
        free(tmp_path);
        return GB_ERR_IO;
    }
#endif

    free(tmp_path);
    cart->ram_dirty = false;
    return GB_OK;
}

GbResult gb_cart_load_battery(GbCart *cart, const char *sav_path) {
    if (!cart || !sav_path) {
        return GB_ERR_NULL;
    }
    if (!cart->has_battery) {
        return GB_OK;
    }

    FILE *fp = fopen(sav_path, "rb");
    if (!fp) {
        return GB_ERR_IO;
    }

    if (cart->ram && cart->ram_size > 0) {
        size_t nread = fread(cart->ram, 1, cart->ram_size, fp);
        if (nread != cart->ram_size) {
            fclose(fp);
            return GB_ERR_IO;
        }
        if (cart->mbc_type == GB_MBC_MBC2) {
            for (size_t i = 0; i < cart->ram_size; ++i) {
                cart->ram[i] &= 0x0Fu;
            }
        }
    }

    if (cart->has_rtc) {
        uint8_t rtc_buf[48];
        size_t nread = fread(rtc_buf, 1, sizeof(rtc_buf), fp);
        if (nread == sizeof(rtc_buf)) {
            cart->rtc.sec = (uint8_t)(read_le32(rtc_buf + 0) & 0x3Fu);
            cart->rtc.min = (uint8_t)(read_le32(rtc_buf + 4) & 0x3Fu);
            cart->rtc.hour = (uint8_t)(read_le32(rtc_buf + 8) & 0x1Fu);
            cart->rtc.day_low = (uint8_t)(read_le32(rtc_buf + 12) & 0xFFu);
            cart->rtc.day_high = (uint8_t)(read_le32(rtc_buf + 16) & 0xC1u);
            cart->rtc.latch_sec = (uint8_t)(read_le32(rtc_buf + 20) & 0x3Fu);
            cart->rtc.latch_min = (uint8_t)(read_le32(rtc_buf + 24) & 0x3Fu);
            cart->rtc.latch_hour = (uint8_t)(read_le32(rtc_buf + 28) & 0x1Fu);
            cart->rtc.latch_day_low = (uint8_t)(read_le32(rtc_buf + 32) & 0xFFu);
            cart->rtc.latch_day_high = (uint8_t)(read_le32(rtc_buf + 36) & 0xC1u);
            cart->rtc.last_time = (int64_t)read_le64(rtc_buf + 40);
            gb_cart_rtc_advance(cart, cart_now_seconds(cart));
        } else {
            cart->rtc.last_time = cart_now_seconds(cart);
        }
    }

    fclose(fp);
    cart->ram_dirty = false;
    return GB_OK;
}

const char *gb_cart_mbc_name(const GbCart *cart) {
    if (!cart) {
        return "None";
    }
    switch (cart->mbc_type) {
    case GB_MBC_NONE: return "ROM ONLY";
    case GB_MBC_MBC1: return cart->is_mbc1m ? "MBC1M" : "MBC1";
    case GB_MBC_MBC2: return "MBC2";
    case GB_MBC_MBC3: return cart->has_rtc ? "MBC3+RTC" : "MBC3";
    case GB_MBC_MBC5: return cart->has_rumble ? "MBC5+RUMBLE" : "MBC5";
    default:          return "Unknown";
    }
}
