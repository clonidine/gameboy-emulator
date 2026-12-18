#ifndef DMGCORE_PPU_H
#define DMGCORE_PPU_H

#include "gb_types.h"

typedef enum GbPpuMode {
    GB_PPU_MODE_HBLANK = 0,
    GB_PPU_MODE_VBLANK = 1,
    GB_PPU_MODE_OAM    = 2,
    GB_PPU_MODE_DRAW   = 3
} GbPpuMode;

typedef struct GbBgPixel {
    uint8_t color; /* 0..3 raw tile color index */
} GbBgPixel;

typedef struct GbObjPixel {
    uint8_t color;    /* 0..3 (0 = transparent) */
    uint8_t palette;  /* 0 = OBP0, 1 = OBP1 */
    uint8_t bg_prio;  /* 1 = behind BG colors 1..3 */
    uint8_t oam_x;    /* Sprite X coordinate (for priority comparison) */
    uint8_t oam_idx;  /* OAM index 0..39 (tie-breaker on DMG) */
} GbObjPixel;

typedef struct GbSpriteEntry {
    uint8_t y;
    uint8_t x;
    uint8_t tile;
    uint8_t attr;
    uint8_t oam_idx;
    bool fetched;
} GbSpriteEntry;

typedef enum GbFetchState {
    GB_FETCH_TILE = 0,
    GB_FETCH_DATA_LOW = 1,
    GB_FETCH_DATA_HIGH = 2,
    GB_FETCH_SLEEP = 3,
    GB_FETCH_PUSH = 4
} GbFetchState;

typedef struct GbPpu {
    /* Hardware registers */
    uint8_t lcdc; /* 0xFF40 */
    uint8_t stat; /* 0xFF41 (bits 3..6 writable) */
    uint8_t scy;  /* 0xFF42 */
    uint8_t scx;  /* 0xFF43 */
    uint8_t ly;   /* 0xFF44 */
    uint8_t lyc;  /* 0xFF45 */
    uint8_t bgp;  /* 0xFF47 */
    uint8_t obp0; /* 0xFF48 */
    uint8_t obp1; /* 0xFF49 */
    uint8_t wy;   /* 0xFF4A */
    uint8_t wx;   /* 0xFF4B */

    /* Timing state */
    GbPpuMode mode;
    uint16_t dot;          /* Dot within current scanline (0..455) */
    bool stat_irq_line;    /* Shared rising-edge STAT IRQ line */
    bool lcd_just_enabled; /* First frame blanking after LCD enable */
    bool line153_quirk;    /* True once LY wraps to 0 on line 153 dot 4 */
    bool frame_ready;

    /* Window state */
    bool wy_triggered;     /* Set when LCD enabled & LY == WY at start of line */
    bool window_active;    /* Currently fetching window tiles on this scanline */
    uint8_t win_line;      /* Internal window line counter */
    bool window_drew_line; /* True if window actually rendered pixels this line */

    /* Mode 2 OAM scan */
    GbSpriteEntry scan_sprites[10];
    uint8_t sprite_count;

    /* Mode 3 pixel FIFOs (ring buffers of size 16) */
    GbBgPixel bg_fifo[16];
    uint8_t bg_head;
    uint8_t bg_len;

    GbObjPixel obj_fifo[16];
    uint8_t obj_head;
    uint8_t obj_len;

    /* Mode 3 fetcher state */
    GbFetchState fetch_state;
    uint8_t fetch_dot;
    uint8_t fetch_x;       /* Tile column offset (0..31) */
    uint8_t fetch_tile;
    uint8_t fetch_lo;
    uint8_t fetch_hi;
    uint8_t scx_discard;   /* Pixels left to discard for SCX % 8 */
    uint8_t pixel_x;       /* Screen X pixel being output (0..159) */
    bool sprite_fetching;
    uint8_t active_sprite;
    uint8_t sprite_fetch_dot;
    uint8_t sprite_fetch_lo;
    uint8_t sprite_fetch_hi;

    /* Output buffers */
    uint8_t shade_fb[GB_SCREEN_W * GB_SCREEN_H]; /* Raw DMG shade 0..3 */
    uint32_t argb_fb[GB_SCREEN_W * GB_SCREEN_H]; /* ARGB8888 output */
    uint32_t palette[4];

    /* Diagnostic counters */
    uint64_t frame_count;
} GbPpu;

extern const GbPalette GB_PALETTES[];
extern const size_t GB_PALETTE_COUNT;

void gb_ppu_init(GbPpu *p, bool skip_boot_rom);
void gb_ppu_set_palette(GbPpu *p, const uint32_t colors[4]);
void gb_ppu_refresh_argb(GbPpu *p);
void gb_ppu_tick_tcycle(Gb *gb);
uint8_t gb_ppu_read(const GbPpu *p, uint16_t addr);
void gb_ppu_write(Gb *gb, uint16_t addr, uint8_t value);
bool gb_ppu_vram_accessible(const GbPpu *p);
bool gb_ppu_oam_accessible(const GbPpu *p);

#endif /* DMGCORE_PPU_H */
