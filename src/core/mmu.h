#ifndef DMGCORE_MMU_H
#define DMGCORE_MMU_H

#include "gb_types.h"

typedef struct GbDma {
    bool active;
    bool pending;       /* True during startup delay before first transfer */
    uint8_t delay;      /* M-cycles remaining before transfer starts */
    uint8_t src_high;   /* Value written to FF46 */
    uint8_t index;      /* 0..159 bytes transferred */
    bool restart_pending;
    uint8_t restart_delay;
    uint8_t restart_src_high;
    bool bus_locked;    /* True while active transfer blocks external bus */
} GbDma;

typedef struct GbMmu {
    uint8_t vram[0x2000];
    uint8_t wram[0x2000];
    uint8_t oam[0x00A0];
    uint8_t hram[0x007F];
    uint8_t ie_reg; /* 0xFFFF */
    uint8_t if_reg; /* 0xFF0F (bits 0..4 stored) */

    /* Optional DMG boot ROM (256 bytes, user-supplied only) */
    uint8_t boot_rom[0x0100];
    bool has_boot_rom;
    bool boot_rom_enabled;

    GbDma dma;
} GbMmu;

void gb_mmu_init(GbMmu *m, bool skip_boot_rom);
void gb_mmu_tick_dma_mcycle(Gb *gb);

/* Bus access WITH M-cycle ticking (used by CPU instructions) */
uint8_t gb_bus_read(Gb *gb, uint16_t addr);
void gb_bus_write(Gb *gb, uint16_t addr, uint8_t value);

/* Raw access WITHOUT M-cycle ticking (used by hardware internals, tests, DMA, debugger) */
uint8_t gb_mem_read_raw(Gb *gb, uint16_t addr);
void gb_mem_write_raw(Gb *gb, uint16_t addr, uint8_t value);

/* DMG OAM corruption helper (for inc/dec rr, etc.) */
void gb_oam_bug_trigger(Gb *gb, uint16_t addr, bool is_write);

#endif /* DMGCORE_MMU_H */
