#ifndef DMGCORE_GB_H
#define DMGCORE_GB_H

#include "apu.h"
#include "cart.h"
#include "cpu.h"
#include "gb_types.h"
#include "joypad.h"
#include "mmu.h"
#include "ppu.h"
#include "savestate.h"
#include "serial.h"
#include "timer.h"

struct Gb {
    GbCpu cpu;
    GbMmu mmu;
    GbPpu ppu;
    GbApu apu;
    GbTimer timer;
    GbSerial serial;
    GbJoypad joypad;
    GbCart cart;

    bool cart_loaded;
    bool use_boot_rom;

    uint64_t total_tcycles;
    uint32_t step_tcycles; /* T-cycles accumulated during current CPU step */
};

Gb *gb_create(void);
void gb_destroy(Gb *gb);

GbResult gb_load_rom_memory(Gb *gb, const uint8_t *data, size_t size);
GbResult gb_load_rom_file(Gb *gb, const char *path);
GbResult gb_load_boot_rom_file(Gb *gb, const char *path);
void gb_unload_rom(Gb *gb);

void gb_reset(Gb *gb);

/* Core timing primitive: advances all subsystems by 1 M-cycle (4 T-cycles) */
void gb_tick_mcycle(Gb *gb);
void gb_request_interrupt(Gb *gb, uint8_t bit);

/* Execution */
uint32_t gb_step(Gb *gb);
void gb_run_frame(Gb *gb);
void gb_run_cycles(Gb *gb, uint64_t tcycles);

/* Input & Output helpers */
void gb_set_button(Gb *gb, GbButton btn, bool pressed);
void gb_set_palette(Gb *gb, size_t palette_index);
void gb_set_palette_colors(Gb *gb, const uint32_t colors[4]);
void gb_set_audio_channel_mute(Gb *gb, uint8_t channel_index, bool muted);
const uint32_t *gb_get_framebuffer(const Gb *gb);

/* Callbacks */
void gb_set_serial_callback(Gb *gb, GbSerialCallback cb, void *userdata);
void gb_set_audio_callback(Gb *gb, GbAudioCallback cb, void *userdata);
void gb_set_breakpoint_callback(Gb *gb, GbBreakpointCallback cb, void *userdata, bool enable_ld_b_b);
void gb_set_clock_callback(Gb *gb, GbClockCallback cb, void *userdata);

/* Battery persistence */
GbResult gb_save_battery(Gb *gb, const char *sav_path);
GbResult gb_load_battery(Gb *gb, const char *sav_path);

#endif /* DMGCORE_GB_H */
