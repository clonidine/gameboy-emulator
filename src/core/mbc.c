#include "cart.h"

#include <time.h>

static int64_t mbc_now_seconds(const GbCart *cart) {
    if (cart->clock_cb) {
        return cart->clock_cb(cart->clock_userdata);
    }
    return (int64_t)time(NULL);
}

static size_t mbc_wrap_rom_bank(const GbCart *cart, size_t bank) {
    if (cart->rom_banks == 0) {
        return 0;
    }
    return bank % cart->rom_banks;
}

static size_t mbc_wrap_ram_bank(const GbCart *cart, size_t bank) {
    if (cart->ram_banks == 0) {
        return 0;
    }
    return bank % cart->ram_banks;
}

static uint8_t mbc_read_rom_bank(const GbCart *cart, size_t bank, uint16_t offset) {
    if (!cart->rom || cart->rom_size == 0) {
        return 0xFFu;
    }
    size_t b = mbc_wrap_rom_bank(cart, bank);
    size_t idx = b * 0x4000u + (size_t)offset;
    if (idx >= cart->rom_size) {
        return 0xFFu;
    }
    return cart->rom[idx];
}

uint8_t gb_mbc_read_rom(GbCart *cart, uint16_t addr) {
    if (!cart || !cart->rom) {
        return 0xFFu;
    }

    switch (cart->mbc_type) {
    case GB_MBC_NONE:
        return addr < cart->rom_size ? cart->rom[addr] : 0xFFu;

    case GB_MBC_MBC1: {
        uint16_t low5 = cart->rom_bank & 0x1Fu;
        if (low5 == 0) {
            low5 = 1u;
        }
        uint16_t high2 = cart->ram_bank & 0x03u;
        if (addr < 0x4000u) {
            size_t bank0 = 0;
            if (cart->banking_mode == 1u) {
                bank0 = cart->is_mbc1m ? ((size_t)high2 << 4) : ((size_t)high2 << 5);
            }
            return mbc_read_rom_bank(cart, bank0, addr);
        } else {
            size_t bank1 = cart->is_mbc1m
                               ? (((size_t)high2 << 4) | (size_t)(low5 & 0x0Fu))
                               : (((size_t)high2 << 5) | (size_t)low5);
            return mbc_read_rom_bank(cart, bank1, (uint16_t)(addr - 0x4000u));
        }
    }

    case GB_MBC_MBC2:
        if (addr < 0x4000u) {
            return mbc_read_rom_bank(cart, 0, addr);
        } else {
            size_t bank = cart->rom_bank & 0x0Fu;
            if (bank == 0) {
                bank = 1u;
            }
            return mbc_read_rom_bank(cart, bank, (uint16_t)(addr - 0x4000u));
        }

    case GB_MBC_MBC3:
        if (addr < 0x4000u) {
            return mbc_read_rom_bank(cart, 0, addr);
        } else {
            size_t bank = cart->rom_bank & 0x7Fu;
            if (bank == 0) {
                bank = 1u;
            }
            return mbc_read_rom_bank(cart, bank, (uint16_t)(addr - 0x4000u));
        }

    case GB_MBC_MBC5:
        if (addr < 0x4000u) {
            return mbc_read_rom_bank(cart, 0, addr);
        } else {
            size_t bank = cart->rom_bank & 0x1FFu; /* Bank 0 IS valid on MBC5 */
            return mbc_read_rom_bank(cart, bank, (uint16_t)(addr - 0x4000u));
        }

    default:
        return 0xFFu;
    }
}

void gb_mbc_write_rom(GbCart *cart, uint16_t addr, uint8_t value) {
    if (!cart) {
        return;
    }

    switch (cart->mbc_type) {
    case GB_MBC_NONE:
        break;

    case GB_MBC_MBC1:
        if (addr < 0x2000u) {
            cart->ram_enabled = ((value & 0x0Fu) == 0x0Au);
        } else if (addr < 0x4000u) {
            cart->rom_bank = value & 0x1Fu;
        } else if (addr < 0x6000u) {
            cart->ram_bank = value & 0x03u;
        } else {
            cart->banking_mode = value & 0x01u;
        }
        break;

    case GB_MBC_MBC2:
        if (addr < 0x4000u) {
            if ((addr & 0x0100u) == 0) {
                cart->ram_enabled = ((value & 0x0Fu) == 0x0Au);
            } else {
                uint8_t b = value & 0x0Fu;
                cart->rom_bank = b == 0 ? 1u : b;
            }
        }
        break;

    case GB_MBC_MBC3:
        if (addr < 0x2000u) {
            cart->ram_enabled = ((value & 0x0Fu) == 0x0Au);
        } else if (addr < 0x4000u) {
            uint8_t b = value & 0x7Fu;
            cart->rom_bank = b == 0 ? 1u : b;
        } else if (addr < 0x6000u) {
            cart->ram_bank = value;
        } else {
            if (cart->has_rtc) {
                if (cart->rtc.latch_state == 0u && value == 0x00u) {
                    cart->rtc.latch_state = 1u;
                } else if (cart->rtc.latch_state == 1u && value == 0x01u) {
                    gb_cart_rtc_advance(cart, mbc_now_seconds(cart));
                    cart->rtc.latch_sec = cart->rtc.sec;
                    cart->rtc.latch_min = cart->rtc.min;
                    cart->rtc.latch_hour = cart->rtc.hour;
                    cart->rtc.latch_day_low = cart->rtc.day_low;
                    cart->rtc.latch_day_high = cart->rtc.day_high;
                    cart->rtc.latch_state = 0u;
                } else {
                    cart->rtc.latch_state = (value == 0x00u) ? 1u : 0u;
                }
            }
        }
        break;

    case GB_MBC_MBC5:
        if (addr < 0x2000u) {
            cart->ram_enabled = ((value & 0x0Fu) == 0x0Au);
        } else if (addr < 0x3000u) {
            cart->rom_bank = (uint16_t)((cart->rom_bank & 0x100u) | value);
        } else if (addr < 0x4000u) {
            cart->rom_bank = (uint16_t)((cart->rom_bank & 0x0FFu) | (((uint16_t)(value & 0x01u)) << 8));
        } else if (addr < 0x6000u) {
            if (cart->has_rumble) {
                cart->rumble_on = (value & 0x08u) != 0;
                cart->ram_bank = value & 0x07u;
            } else {
                cart->ram_bank = value & 0x0Fu;
            }
        }
        break;

    default:
        break;
    }
}

uint8_t gb_mbc_read_ram(GbCart *cart, uint16_t addr) {
    if (!cart) {
        return 0xFFu;
    }
    uint16_t offset = (uint16_t)(addr - 0xA000u);

    switch (cart->mbc_type) {
    case GB_MBC_NONE:
        if (!cart->ram || cart->ram_size == 0) {
            return 0xFFu;
        }
        return cart->ram[offset % cart->ram_size];

    case GB_MBC_MBC1: {
        if (!cart->ram_enabled || !cart->ram || cart->ram_size == 0) {
            return 0xFFu;
        }
        size_t bank = (cart->banking_mode == 1u) ? (cart->ram_bank & 0x03u) : 0u;
        size_t idx = mbc_wrap_ram_bank(cart, bank) * 0x2000u + offset;
        if (idx >= cart->ram_size) {
            idx %= cart->ram_size;
        }
        return cart->ram[idx];
    }

    case GB_MBC_MBC2:
        if (!cart->ram_enabled || !cart->ram) {
            return 0xFFu;
        }
        return (uint8_t)(0xF0u | (cart->ram[offset & 0x01FFu] & 0x0Fu));

    case GB_MBC_MBC3:
        if (!cart->ram_enabled) {
            return 0xFFu;
        }
        if (cart->ram_bank <= 0x03u) {
            if (!cart->ram || cart->ram_size == 0) {
                return 0xFFu;
            }
            size_t idx = mbc_wrap_ram_bank(cart, cart->ram_bank) * 0x2000u + offset;
            if (idx >= cart->ram_size) {
                idx %= cart->ram_size;
            }
            return cart->ram[idx];
        }
        if (cart->has_rtc) {
            switch (cart->ram_bank) {
            case 0x08: return cart->rtc.latch_sec;
            case 0x09: return cart->rtc.latch_min;
            case 0x0A: return cart->rtc.latch_hour;
            case 0x0B: return cart->rtc.latch_day_low;
            case 0x0C: return cart->rtc.latch_day_high;
            default:   return 0xFFu;
            }
        }
        return 0xFFu;

    case GB_MBC_MBC5: {
        if (!cart->ram_enabled || !cart->ram || cart->ram_size == 0) {
            return 0xFFu;
        }
        size_t idx = mbc_wrap_ram_bank(cart, cart->ram_bank & 0x0Fu) * 0x2000u + offset;
        if (idx >= cart->ram_size) {
            idx %= cart->ram_size;
        }
        return cart->ram[idx];
    }

    default:
        return 0xFFu;
    }
}

void gb_mbc_write_ram(GbCart *cart, uint16_t addr, uint8_t value) {
    if (!cart) {
        return;
    }
    uint16_t offset = (uint16_t)(addr - 0xA000u);

    switch (cart->mbc_type) {
    case GB_MBC_NONE:
        if (cart->ram && cart->ram_size > 0) {
            cart->ram[offset % cart->ram_size] = value;
            cart->ram_dirty = true;
        }
        break;

    case GB_MBC_MBC1: {
        if (!cart->ram_enabled || !cart->ram || cart->ram_size == 0) {
            return;
        }
        size_t bank = (cart->banking_mode == 1u) ? (cart->ram_bank & 0x03u) : 0u;
        size_t idx = mbc_wrap_ram_bank(cart, bank) * 0x2000u + offset;
        if (idx >= cart->ram_size) {
            idx %= cart->ram_size;
        }
        cart->ram[idx] = value;
        cart->ram_dirty = true;
        break;
    }

    case GB_MBC_MBC2:
        if (!cart->ram_enabled || !cart->ram) {
            return;
        }
        cart->ram[offset & 0x01FFu] = value & 0x0Fu;
        cart->ram_dirty = true;
        break;

    case GB_MBC_MBC3:
        if (!cart->ram_enabled) {
            return;
        }
        if (cart->ram_bank <= 0x03u) {
            if (!cart->ram || cart->ram_size == 0) {
                return;
            }
            size_t idx = mbc_wrap_ram_bank(cart, cart->ram_bank) * 0x2000u + offset;
            if (idx >= cart->ram_size) {
                idx %= cart->ram_size;
            }
            cart->ram[idx] = value;
            cart->ram_dirty = true;
        } else if (cart->has_rtc) {
            int64_t now = mbc_now_seconds(cart);
            gb_cart_rtc_advance(cart, now);
            switch (cart->ram_bank) {
            case 0x08: cart->rtc.sec = value & 0x3Fu; break;
            case 0x09: cart->rtc.min = value & 0x3Fu; break;
            case 0x0A: cart->rtc.hour = value & 0x1Fu; break;
            case 0x0B: cart->rtc.day_low = value; break;
            case 0x0C: cart->rtc.day_high = value & 0xC1u; break;
            default: break;
            }
            cart->rtc.last_time = now;
            cart->ram_dirty = true;
        }
        break;

    case GB_MBC_MBC5: {
        if (!cart->ram_enabled || !cart->ram || cart->ram_size == 0) {
            return;
        }
        size_t idx = mbc_wrap_ram_bank(cart, cart->ram_bank & 0x0Fu) * 0x2000u + offset;
        if (idx >= cart->ram_size) {
            idx %= cart->ram_size;
        }
        cart->ram[idx] = value;
        cart->ram_dirty = true;
        break;
    }

    default:
        break;
    }
}
