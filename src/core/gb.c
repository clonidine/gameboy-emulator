#include "gb.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *gb_result_string(GbResult res) {
    switch (res) {
    case GB_OK:                 return "OK";
    case GB_ERR_NULL:           return "Null pointer argument";
    case GB_ERR_NOMEM:          return "Out of memory";
    case GB_ERR_IO:             return "I/O error";
    case GB_ERR_INVALID_ROM:    return "Invalid ROM file or size";
    case GB_ERR_UNSUPPORTED_MBC:return "Unsupported cartridge MBC type";
    case GB_ERR_INVALID_STATE:  return "Invalid save state format or version";
    case GB_ERR_STATE_MISMATCH: return "Save state belongs to a different ROM";
    case GB_ERR_STATE_CORRUPT:  return "Save state checksum mismatch";
    default:                    return "Unknown error";
    }
}

Gb *gb_create(void) {
    Gb *gb = (Gb *)calloc(1, sizeof(Gb));
    if (!gb) {
        return NULL;
    }
    gb_reset(gb);
    return gb;
}

void gb_destroy(Gb *gb) {
    if (!gb) {
        return;
    }
    gb_cart_destroy(&gb->cart);
    free(gb);
}

GbResult gb_load_rom_memory(Gb *gb, const uint8_t *data, size_t size) {
    if (!gb || !data) {
        return GB_ERR_NULL;
    }
    GbResult res = gb_cart_load_memory(&gb->cart, data, size);
    if (res != GB_OK) {
        gb->cart_loaded = false;
        return res;
    }
    gb->cart_loaded = true;
    gb_reset(gb);
    return GB_OK;
}

GbResult gb_load_rom_file(Gb *gb, const char *path) {
    if (!gb || !path) {
        return GB_ERR_NULL;
    }
    GbResult res = gb_cart_load_file(&gb->cart, path);
    if (res != GB_OK) {
        gb->cart_loaded = false;
        return res;
    }
    gb->cart_loaded = true;
    gb_reset(gb);
    return GB_OK;
}

GbResult gb_load_boot_rom_file(Gb *gb, const char *path) {
    if (!gb || !path) {
        return GB_ERR_NULL;
    }
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        return GB_ERR_IO;
    }
    uint8_t buf[0x0100];
    size_t n = fread(buf, 1, sizeof(buf), fp);
    fclose(fp);
    if (n != sizeof(buf)) {
        return GB_ERR_INVALID_ROM;
    }
    memcpy(gb->mmu.boot_rom, buf, sizeof(buf));
    gb->mmu.has_boot_rom = true;
    gb->use_boot_rom = true;
    gb_reset(gb);
    return GB_OK;
}

void gb_unload_rom(Gb *gb) {
    if (!gb) {
        return;
    }
    gb_cart_destroy(&gb->cart);
    gb->cart_loaded = false;
    gb_reset(gb);
}

void gb_reset(Gb *gb) {
    if (!gb) {
        return;
    }
    bool skip_boot = !(gb->use_boot_rom && gb->mmu.has_boot_rom);

    /* Preserve user callbacks and palette across reset */
    GbSerialCallback ser_cb = gb->serial.callback;
    void *ser_ud = gb->serial.userdata;
    GbAudioCallback aud_cb = gb->apu.callback;
    void *aud_ud = gb->apu.userdata;
    uint8_t aud_mute = gb->apu.user_mute_mask;
    GbBreakpointCallback bp_cb = gb->cpu.bp_cb;
    void *bp_ud = gb->cpu.bp_userdata;
    bool bp_ldbb = gb->cpu.bp_on_ld_b_b;
    uint32_t pal[4];
    bool had_pal = (gb->ppu.palette[0] != 0u || gb->ppu.palette[3] != 0u);
    if (had_pal) {
        memcpy(pal, gb->ppu.palette, sizeof(pal));
    }

    gb_cpu_init(&gb->cpu, skip_boot);
    gb_mmu_init(&gb->mmu, skip_boot);
    gb_ppu_init(&gb->ppu, skip_boot);
    gb_apu_init(&gb->apu, skip_boot);
    gb_timer_init(&gb->timer, skip_boot);
    gb_serial_init(&gb->serial);
    gb_joypad_init(&gb->joypad);
    if (gb->cart_loaded) {
        gb_cart_reset(&gb->cart);
    }

    gb->serial.callback = ser_cb;
    gb->serial.userdata = ser_ud;
    gb->apu.callback = aud_cb;
    gb->apu.userdata = aud_ud;
    gb->apu.user_mute_mask = aud_mute;
    gb->cpu.bp_cb = bp_cb;
    gb->cpu.bp_userdata = bp_ud;
    gb->cpu.bp_on_ld_b_b = bp_ldbb;
    if (had_pal) {
        gb_ppu_set_palette(&gb->ppu, pal);
    }

    gb->total_tcycles = 0u;
    gb->step_tcycles = 0u;
}

void gb_request_interrupt(Gb *gb, uint8_t bit) {
    gb->mmu.if_reg |= (uint8_t)(bit & 0x1Fu);
}

void gb_tick_mcycle(Gb *gb) {
    for (int t = 0; t < 4; ++t) {
        gb_timer_tick_tcycle(gb);
        gb_ppu_tick_tcycle(gb);
    }
    gb_mmu_tick_dma_mcycle(gb);
    gb_serial_tick_mcycle(gb);
    gb_apu_tick_mcycle(gb);
    gb->total_tcycles += 4u;
    gb->step_tcycles += 4u;
}

uint32_t gb_step(Gb *gb) {
    if (!gb) {
        return 0u;
    }
    return gb_cpu_step(gb);
}

void gb_run_frame(Gb *gb) {
    if (!gb) {
        return;
    }
    gb->ppu.frame_ready = false;
    uint32_t budget = 0u;
    /* Run until VBlank frame completes, or 1 frame worth of cycles if LCD is off */
    while (!gb->ppu.frame_ready && budget < GB_FRAME_DOTS) {
        uint32_t cyc = gb_cpu_step(gb);
        if (cyc == 0u) {
            break;
        }
        budget += cyc;
    }
}

void gb_run_cycles(Gb *gb, uint64_t tcycles) {
    if (!gb) {
        return;
    }
    uint64_t target = gb->total_tcycles + tcycles;
    while (gb->total_tcycles < target) {
        if (gb_cpu_step(gb) == 0u) {
            break;
        }
    }
}

void gb_set_button(Gb *gb, GbButton btn, bool pressed) {
    if (!gb) {
        return;
    }
    gb_joypad_set_button(gb, btn, pressed);
}

void gb_set_palette(Gb *gb, size_t palette_index) {
    if (!gb || palette_index >= GB_PALETTE_COUNT) {
        return;
    }
    gb_ppu_set_palette(&gb->ppu, GB_PALETTES[palette_index].colors);
}

void gb_set_palette_colors(Gb *gb, const uint32_t colors[4]) {
    if (!gb || !colors) {
        return;
    }
    gb_ppu_set_palette(&gb->ppu, colors);
}

void gb_set_audio_channel_mute(Gb *gb, uint8_t channel_index, bool muted) {
    if (!gb || channel_index >= 4u) {
        return;
    }
    uint8_t bit = (uint8_t)(1u << channel_index);
    if (muted) {
        gb->apu.user_mute_mask |= bit;
    } else {
        gb->apu.user_mute_mask &= (uint8_t)~bit;
    }
}

const uint32_t *gb_get_framebuffer(const Gb *gb) {
    return gb ? gb->ppu.argb_fb : NULL;
}

void gb_set_serial_callback(Gb *gb, GbSerialCallback cb, void *userdata) {
    if (!gb) {
        return;
    }
    gb->serial.callback = cb;
    gb->serial.userdata = userdata;
}

void gb_set_audio_callback(Gb *gb, GbAudioCallback cb, void *userdata) {
    if (!gb) {
        return;
    }
    gb->apu.callback = cb;
    gb->apu.userdata = userdata;
}

void gb_set_breakpoint_callback(Gb *gb, GbBreakpointCallback cb, void *userdata, bool enable_ld_b_b) {
    if (!gb) {
        return;
    }
    gb->cpu.bp_cb = cb;
    gb->cpu.bp_userdata = userdata;
    gb->cpu.bp_on_ld_b_b = enable_ld_b_b;
}

void gb_set_clock_callback(Gb *gb, GbClockCallback cb, void *userdata) {
    if (!gb) {
        return;
    }
    gb_cart_set_clock_callback(&gb->cart, cb, userdata);
}

GbResult gb_save_battery(Gb *gb, const char *sav_path) {
    if (!gb || !sav_path) {
        return GB_ERR_NULL;
    }
    if (!gb->cart_loaded) {
        return GB_OK;
    }
    return gb_cart_save_battery(&gb->cart, sav_path);
}

GbResult gb_load_battery(Gb *gb, const char *sav_path) {
    if (!gb || !sav_path) {
        return GB_ERR_NULL;
    }
    if (!gb->cart_loaded) {
        return GB_OK;
    }
    return gb_cart_load_battery(&gb->cart, sav_path);
}
