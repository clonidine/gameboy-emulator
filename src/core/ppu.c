#include "gb.h"

#include <string.h>

const GbPalette GB_PALETTES[] = {
    {"Classic DMG Green", {0xFFE0F8D0u, 0xFF88C070u, 0xFF346856u, 0xFF081820u}},
    {"Original Olive LCD", {0xFF9BBC0Fu, 0xFF8BAC0Fu, 0xFF306230u, 0xFF0F380Fu}},
    {"Game Boy Pocket Gray", {0xFFE8E8E8u, 0xFFA0A0A0u, 0xFF585858u, 0xFF181818u}},
    {"Crisp Paper", {0xFFFBF8F1u, 0xFFC2BFB5u, 0xFF706D64u, 0xFF1E1C18u}},
    {"Amber Monitor", {0xFFFFE5B4u, 0xFFD99A4Eu, 0xFF8A4B08u, 0xFF2B1400u}},
    {"High Contrast Mono", {0xFFFFFFFFu, 0xFFAAAAAAu, 0xFF555555u, 0xFF000000u}},
};

const size_t GB_PALETTE_COUNT = sizeof(GB_PALETTES) / sizeof(GB_PALETTES[0]);

static bool lcd_enabled(const GbPpu *p) {
    return (p->lcdc & 0x80u) != 0;
}

static void update_stat_irq(Gb *gb) {
    GbPpu *p = &gb->ppu;
    if (!lcd_enabled(p)) {
        return;
    }

    uint8_t cmp_ly = p->line153_quirk ? 0u : p->ly;
    bool ly_match = (cmp_ly == p->lyc);
    if (ly_match) {
        p->stat |= 0x04u;
    } else {
        p->stat &= 0xFBu;
    }

    bool irq = (ly_match && (p->stat & 0x40u) != 0) ||
               (p->mode == GB_PPU_MODE_HBLANK && (p->stat & 0x08u) != 0) ||
               (p->mode == GB_PPU_MODE_VBLANK && (p->stat & 0x10u) != 0) ||
               (p->mode == GB_PPU_MODE_OAM && (p->stat & 0x20u) != 0);

    if (irq && !p->stat_irq_line) {
        gb_request_interrupt(gb, GB_IF_STAT);
    }
    p->stat_irq_line = irq;
}

static void set_mode(Gb *gb, GbPpuMode mode) {
    gb->ppu.mode = mode;
    gb->ppu.stat = (uint8_t)((gb->ppu.stat & 0xFCu) | (uint8_t)mode);
    update_stat_irq(gb);
}

static uint8_t map_palette(uint8_t reg, uint8_t color) {
    return (uint8_t)((reg >> ((color & 3u) * 2u)) & 3u);
}

static void bg_fifo_clear(GbPpu *p) {
    p->bg_head = 0u;
    p->bg_len = 0u;
}

static void bg_fifo_push(GbPpu *p, uint8_t color) {
    if (p->bg_len >= 16u) {
        return;
    }
    uint8_t idx = (uint8_t)((p->bg_head + p->bg_len) & 15u);
    p->bg_fifo[idx].color = color;
    p->bg_len++;
}

static uint8_t bg_fifo_pop(GbPpu *p) {
    uint8_t c = p->bg_fifo[p->bg_head].color;
    p->bg_head = (uint8_t)((p->bg_head + 1u) & 15u);
    p->bg_len--;
    return c;
}

static void obj_fifo_clear(GbPpu *p) {
    p->obj_head = 0u;
    p->obj_len = 0u;
}

static bool obj_fifo_has_pixel(const GbPpu *p) {
    return p->obj_len > 0u;
}

static GbObjPixel obj_fifo_pop(GbPpu *p) {
    GbObjPixel px = p->obj_fifo[p->obj_head];
    p->obj_head = (uint8_t)((p->obj_head + 1u) & 15u);
    p->obj_len--;
    return px;
}

static void obj_fifo_merge_sprite(GbPpu *p, const GbSpriteEntry *s, uint8_t lo, uint8_t hi) {
    uint8_t palette = (s->attr & 0x10u) ? 1u : 0u;
    uint8_t bg_prio = (s->attr & 0x80u) ? 1u : 0u;
    bool xflip = (s->attr & 0x20u) != 0;

    /* Pixels clipped off left edge when sprite X < 8 */
    uint8_t start_px = (s->x < 8u) ? (uint8_t)(8u - s->x) : 0u;
    uint8_t count = (uint8_t)(8u - start_px);

    for (uint8_t i = 0; i < count; ++i) {
        uint8_t tile_px = (uint8_t)(start_px + i);
        uint8_t bit = xflip ? tile_px : (uint8_t)(7u - tile_px);
        uint8_t color = (uint8_t)((((hi >> bit) & 1u) << 1) | ((lo >> bit) & 1u));

        GbObjPixel incoming;
        incoming.color = color;
        incoming.palette = palette;
        incoming.bg_prio = bg_prio;
        incoming.oam_x = s->x;
        incoming.oam_idx = s->oam_idx;

        if (i < p->obj_len) {
            uint8_t idx = (uint8_t)((p->obj_head + i) & 15u);
            GbObjPixel *existing = &p->obj_fifo[idx];
            /* DMG priority: non-transparent pixel with smaller X (or smaller OAM index on tie) wins */
            if (existing->color == 0u && incoming.color != 0u) {
                *existing = incoming;
            } else if (incoming.color != 0u &&
                       (incoming.oam_x < existing->oam_x ||
                        (incoming.oam_x == existing->oam_x &&
                         incoming.oam_idx < existing->oam_idx))) {
                *existing = incoming;
            }
        } else {
            uint8_t idx = (uint8_t)((p->obj_head + p->obj_len) & 15u);
            p->obj_fifo[idx] = incoming;
            p->obj_len++;
        }
    }
}

static uint16_t calc_tile_data_addr(uint8_t lcdc, uint8_t tile, uint8_t row) {
    if (lcdc & 0x10u) {
        return (uint16_t)(0x8000u + (uint16_t)tile * 16u + (uint16_t)row * 2u);
    }
    int8_t signed_tile = (int8_t)tile;
    return (uint16_t)((int32_t)0x9000 + (int32_t)signed_tile * 16 + (int32_t)row * 2);
}

static void reset_mode3(GbPpu *p) {
    bg_fifo_clear(p);
    obj_fifo_clear(p);
    /* DMG Mode 3 starts with 12 dots of pipeline startup before pixel 0 (172 + SCX%8 dots) */
    for (int i = 0; i < 12; ++i) {
        bg_fifo_push(p, 0u);
    }
    p->fetch_state = GB_FETCH_TILE;
    p->fetch_dot = 0u;
    p->fetch_x = 0u;
    p->fetch_tile = 0u;
    p->fetch_lo = 0u;
    p->fetch_hi = 0u;
    p->scx_discard = (uint8_t)((p->scx & 7u) + 12u);
    p->pixel_x = 0u;
    p->window_active = false;
    p->window_drew_line = false;
    p->sprite_fetching = false;
    p->active_sprite = 0u;
    p->sprite_fetch_dot = 0u;
}

static void step_bg_fetcher(Gb *gb) {
    GbPpu *p = &gb->ppu;

    switch (p->fetch_state) {
    case GB_FETCH_TILE:
        p->fetch_dot++;
        if (p->fetch_dot >= 2u) {
            p->fetch_dot = 0u;
            uint16_t map_base;
            uint8_t tile_x, tile_y;
            if (p->window_active) {
                map_base = (p->lcdc & 0x40u) ? 0x9C00u : 0x9800u;
                tile_x = p->fetch_x & 31u;
                tile_y = (uint8_t)(p->win_line / 8u);
            } else {
                map_base = (p->lcdc & 0x08u) ? 0x9C00u : 0x9800u;
                tile_x = (uint8_t)(((p->scx / 8u) + p->fetch_x) & 31u);
                tile_y = (uint8_t)(((uint8_t)(p->ly + p->scy)) / 8u);
            }
            uint16_t map_addr = (uint16_t)(map_base + (uint16_t)tile_y * 32u + tile_x);
            p->fetch_tile = gb->mmu.vram[map_addr - 0x8000u];
            p->fetch_state = GB_FETCH_DATA_LOW;
        }
        break;

    case GB_FETCH_DATA_LOW:
        p->fetch_dot++;
        if (p->fetch_dot >= 2u) {
            p->fetch_dot = 0u;
            uint8_t row = p->window_active ? (uint8_t)(p->win_line & 7u)
                                           : (uint8_t)((uint8_t)(p->ly + p->scy) & 7u);
            uint16_t addr = calc_tile_data_addr(p->lcdc, p->fetch_tile, row);
            p->fetch_lo = gb->mmu.vram[addr - 0x8000u];
            p->fetch_state = GB_FETCH_DATA_HIGH;
        }
        break;

    case GB_FETCH_DATA_HIGH:
        p->fetch_dot++;
        if (p->fetch_dot >= 2u) {
            p->fetch_dot = 0u;
            uint8_t row = p->window_active ? (uint8_t)(p->win_line & 7u)
                                           : (uint8_t)((uint8_t)(p->ly + p->scy) & 7u);
            uint16_t addr = (uint16_t)(calc_tile_data_addr(p->lcdc, p->fetch_tile, row) + 1u);
            p->fetch_hi = gb->mmu.vram[addr - 0x8000u];
            p->fetch_state = GB_FETCH_SLEEP;
        }
        break;

    case GB_FETCH_SLEEP:
        p->fetch_dot++;
        if (p->fetch_dot >= 2u) {
            if (p->bg_len <= 8u) {
                for (int bit = 7; bit >= 0; --bit) {
                    uint8_t c = (uint8_t)((((p->fetch_hi >> bit) & 1u) << 1) |
                                          ((p->fetch_lo >> bit) & 1u));
                    bg_fifo_push(p, c);
                }
                p->fetch_x = (uint8_t)((p->fetch_x + 1u) & 31u);
                p->fetch_dot = 0u;
                p->fetch_state = GB_FETCH_TILE;
            } else {
                p->fetch_dot = 2u;
                p->fetch_state = GB_FETCH_PUSH;
            }
        }
        break;

    case GB_FETCH_PUSH:
        if (p->bg_len <= 8u) {
            for (int bit = 7; bit >= 0; --bit) {
                uint8_t c = (uint8_t)((((p->fetch_hi >> bit) & 1u) << 1) |
                                      ((p->fetch_lo >> bit) & 1u));
                bg_fifo_push(p, c);
            }
            p->fetch_x = (uint8_t)((p->fetch_x + 1u) & 31u);
            p->fetch_state = GB_FETCH_TILE;
        }
        break;
    }
}

static int find_ready_sprite(GbPpu *p) {
    if ((p->lcdc & 0x02u) == 0) {
        return -1;
    }
    int best = -1;
    uint8_t target_x = (uint8_t)(p->pixel_x + 8u);
    for (uint8_t i = 0; i < p->sprite_count; ++i) {
        GbSpriteEntry *s = &p->scan_sprites[i];
        if (!s->fetched && s->x <= target_x) {
            if (s->x == 0u) {
                s->fetched = true; /* Off-screen left edge */
                continue;
            }
            if (best < 0 || s->x < p->scan_sprites[best].x ||
                (s->x == p->scan_sprites[best].x && s->oam_idx < p->scan_sprites[best].oam_idx)) {
                best = (int)i;
            }
        }
    }
    return best;
}

static void step_sprite_fetch(Gb *gb) {
    GbPpu *p = &gb->ppu;
    p->sprite_fetch_dot++;

    /* Wait until BG fetcher is ready (6-dot sprite fetch modeled simply and accurately) */
    if (p->sprite_fetch_dot == 2u) {
        GbSpriteEntry *s = &p->scan_sprites[p->active_sprite];
        uint8_t height = (p->lcdc & 0x04u) ? 16u : 8u;
        uint8_t tile = (height == 16u) ? (uint8_t)(s->tile & 0xFEu) : s->tile;
        uint8_t row = (uint8_t)(p->ly + 16u - s->y);
        if (s->attr & 0x40u) {
            row = (uint8_t)((height - 1u) - row);
        }
        uint16_t addr = (uint16_t)(0x8000u + (uint16_t)tile * 16u + (uint16_t)row * 2u);
        p->sprite_fetch_lo = gb->mmu.vram[addr - 0x8000u];
    } else if (p->sprite_fetch_dot == 4u) {
        GbSpriteEntry *s = &p->scan_sprites[p->active_sprite];
        uint8_t height = (p->lcdc & 0x04u) ? 16u : 8u;
        uint8_t tile = (height == 16u) ? (uint8_t)(s->tile & 0xFEu) : s->tile;
        uint8_t row = (uint8_t)(p->ly + 16u - s->y);
        if (s->attr & 0x40u) {
            row = (uint8_t)((height - 1u) - row);
        }
        uint16_t addr = (uint16_t)(0x8000u + (uint16_t)tile * 16u + (uint16_t)row * 2u + 1u);
        p->sprite_fetch_hi = gb->mmu.vram[addr - 0x8000u];
    } else if (p->sprite_fetch_dot >= 6u) {
        GbSpriteEntry *s = &p->scan_sprites[p->active_sprite];
        obj_fifo_merge_sprite(p, s, p->sprite_fetch_lo, p->sprite_fetch_hi);
        s->fetched = true;
        p->sprite_fetching = false;
        p->sprite_fetch_dot = 0u;
    }
}

static void step_mode3(Gb *gb) {
    GbPpu *p = &gb->ppu;

    /* Handle sprite fetch stall */
    if (p->sprite_fetching) {
        step_sprite_fetch(gb);
        return;
    }

    /* Check window trigger (when BG FIFO is active and not yet in window mode) */
    if (!p->window_active && (p->lcdc & 0x20u) != 0 && p->wy_triggered &&
        p->pixel_x + 7u >= p->wx && p->scx_discard == 0u) {
        p->window_active = true;
        p->window_drew_line = true;
        bg_fifo_clear(p);
        p->fetch_state = GB_FETCH_TILE;
        p->fetch_dot = 0u;
        p->fetch_x = 0u;
    }

    /* Advance BG/Window tile fetcher */
    step_bg_fetcher(gb);

    /* Output pixel if BG FIFO has pixels available */
    if (p->bg_len > 0u) {
        /* Handle fine horizontal scroll discard before pixel 0 */
        if (p->scx_discard > 0u) {
            (void)bg_fifo_pop(p);
            p->scx_discard--;
            return;
        }

        /* Check if any sprite starts at current pixel_x */
        int sp_idx = find_ready_sprite(p);
        if (sp_idx >= 0) {
            p->sprite_fetching = true;
            p->active_sprite = (uint8_t)sp_idx;
            p->sprite_fetch_dot = 0u;
            return;
        }

        uint8_t bg_color_idx = bg_fifo_pop(p);
        uint8_t bg_shade = (p->lcdc & 0x01u) ? map_palette(p->bgp, bg_color_idx) : 0u;
        uint8_t final_shade = bg_shade;

        if (obj_fifo_has_pixel(p)) {
            GbObjPixel op = obj_fifo_pop(p);
            if ((p->lcdc & 0x02u) != 0 && op.color != 0u) {
                bool bg_wins = (op.bg_prio != 0u) && ((p->lcdc & 0x01u) != 0) && (bg_color_idx != 0u);
                if (!bg_wins) {
                    uint8_t reg = op.palette ? p->obp1 : p->obp0;
                    final_shade = map_palette(reg, op.color);
                }
            }
        }

        if (p->lcd_just_enabled) {
            final_shade = 0u;
        }

        size_t fb_idx = (size_t)p->ly * GB_SCREEN_W + p->pixel_x;
        p->shade_fb[fb_idx] = final_shade;
        p->argb_fb[fb_idx] = p->palette[final_shade & 3u];
        p->pixel_x++;

        if (p->pixel_x >= GB_SCREEN_W) {
            if (p->window_drew_line) {
                p->win_line++;
            }
            set_mode(gb, GB_PPU_MODE_HBLANK);
        }
    }
}

void gb_ppu_init(GbPpu *p, bool skip_boot_rom) {
    memset(p, 0, sizeof(*p));
    for (int i = 0; i < 4; ++i) {
        p->palette[i] = GB_PALETTES[0].colors[i];
    }
    gb_ppu_refresh_argb(p);

    if (skip_boot_rom) {
        p->lcdc = 0x91u;
        p->stat = 0x82u;
        p->scx = 0x00u;
        p->scy = 0x00u;
        p->ly = 0x00u;
        p->lyc = 0x00u;
        p->bgp = 0xFCu;
        p->obp0 = 0xFFu;
        p->obp1 = 0xFFu;
        p->wy = 0x00u;
        p->wx = 0x00u;
        p->mode = GB_PPU_MODE_OAM;
    } else {
        p->lcdc = 0x00u;
        p->stat = 0x80u;
        p->mode = GB_PPU_MODE_HBLANK;
    }
}

void gb_ppu_set_palette(GbPpu *p, const uint32_t colors[4]) {
    if (!p || !colors) {
        return;
    }
    for (int i = 0; i < 4; ++i) {
        p->palette[i] = colors[i];
    }
    gb_ppu_refresh_argb(p);
}

void gb_ppu_refresh_argb(GbPpu *p) {
    for (size_t i = 0; i < GB_SCREEN_W * GB_SCREEN_H; ++i) {
        p->argb_fb[i] = p->palette[p->shade_fb[i] & 3u];
    }
}

void gb_ppu_tick_tcycle(Gb *gb) {
    GbPpu *p = &gb->ppu;
    if (!lcd_enabled(p)) {
        return;
    }

    if (p->ly < 144u) {
        if (p->lcd_just_enabled && p->ly == 0u) {
            /* DMG first scanline after LCD enable stays in Mode 0 until dot 84, then Mode 3 */
            if (p->dot == 83u) {
                reset_mode3(p);
                set_mode(gb, GB_PPU_MODE_DRAW);
            } else if (p->mode == GB_PPU_MODE_DRAW) {
                step_mode3(gb);
            }
        } else {
            if (p->dot == 0u) {
                set_mode(gb, GB_PPU_MODE_OAM);
                p->sprite_count = 0u;
                if (p->ly == p->wy) {
                    p->wy_triggered = true;
                }
            }
            /* DMG quirk: Mode 2 STAT IRQ fires 4 dots before LY increments (at dot 452) */
            if (p->dot == 452u && p->ly < 143u) {
                if ((p->stat & 0x20u) != 0u && !p->stat_irq_line) {
                    gb_request_interrupt(gb, GB_IF_STAT);
                }
            }

            if (p->dot < 80u) {
                /* Scan one OAM entry every 2 dots */
                if ((p->dot & 1u) == 0u) {
                    uint8_t idx = (uint8_t)(p->dot / 2u);
                    uint8_t base = (uint8_t)(idx * 4u);
                    uint8_t sy = gb->mmu.oam[base + 0u];
                    uint8_t sx = gb->mmu.oam[base + 1u];
                    uint8_t st = gb->mmu.oam[base + 2u];
                    uint8_t sa = gb->mmu.oam[base + 3u];
                    uint8_t height = (p->lcdc & 0x04u) ? 16u : 8u;
                    uint16_t ly16 = (uint16_t)(p->ly + 16u);
                    if (p->sprite_count < 10u && ly16 >= sy && ly16 < (uint16_t)(sy + height)) {
                        GbSpriteEntry *e = &p->scan_sprites[p->sprite_count++];
                        e->y = sy;
                        e->x = sx;
                        e->tile = st;
                        e->attr = sa;
                        e->oam_idx = idx;
                        e->fetched = false;
                    }
                }
                if (p->dot == 79u) {
                    reset_mode3(p);
                    set_mode(gb, GB_PPU_MODE_DRAW);
                }
            } else if (p->mode == GB_PPU_MODE_DRAW) {
                step_mode3(gb);
            }
        }
    } else if (p->ly == 153u) {
        /* DMG line 153 quirk: LY reads as 0 starting at dot 4 */
        if (p->dot == 4u) {
            p->line153_quirk = true;
            update_stat_irq(gb);
        }
    }

    p->dot++;
    if (p->dot >= GB_SCANLINE_DOTS) {
        p->dot = 0u;
        p->ly++;
        if (p->ly == 144u) {
            /* DMG quirk: Mode 2 (OAM) STAT IRQ also fires briefly on entering VBlank */
            if (!p->stat_irq_line && (p->stat & 0x20u) != 0u) {
                gb_request_interrupt(gb, GB_IF_STAT);
            }
            set_mode(gb, GB_PPU_MODE_VBLANK);
            gb_request_interrupt(gb, GB_IF_VBLANK);
            p->frame_ready = true;
            p->frame_count++;
            p->wy_triggered = false;
            p->win_line = 0u;
        } else if (p->ly >= GB_SCANLINES) {
            p->ly = 0u;
            p->line153_quirk = false;
            p->lcd_just_enabled = false;
            set_mode(gb, GB_PPU_MODE_OAM);
            update_stat_irq(gb);
        } else {
            update_stat_irq(gb);
        }
    }
}

uint8_t gb_ppu_read(const GbPpu *p, uint16_t addr) {
    switch (addr) {
    case 0xFF40u: return p->lcdc;
    case 0xFF41u: return (uint8_t)(0x80u | (p->stat & 0x7Fu));
    case 0xFF42u: return p->scy;
    case 0xFF43u: return p->scx;
    case 0xFF44u: return p->line153_quirk ? 0u : p->ly;
    case 0xFF45u: return p->lyc;
    case 0xFF47u: return p->bgp;
    case 0xFF48u: return p->obp0;
    case 0xFF49u: return p->obp1;
    case 0xFF4Au: return p->wy;
    case 0xFF4Bu: return p->wx;
    default:      return 0xFFu;
    }
}

void gb_ppu_write(Gb *gb, uint16_t addr, uint8_t value) {
    GbPpu *p = &gb->ppu;
    switch (addr) {
    case 0xFF40u: {
        bool was_on = lcd_enabled(p);
        p->lcdc = value;
        bool now_on = lcd_enabled(p);
        if (was_on && !now_on) {
            p->ly = 0u;
            p->dot = 0u;
            p->mode = GB_PPU_MODE_HBLANK;
            p->stat = (uint8_t)(p->stat & 0xFCu);
            p->line153_quirk = false;
            p->wy_triggered = false;
            p->win_line = 0u;
            /* Preserve stat_irq_line while LCD is off so re-enabling with bit 2 latched doesn't spuriously re-trigger */
            memset(p->shade_fb, 0, sizeof(p->shade_fb));
            gb_ppu_refresh_argb(p);
        } else if (!was_on && now_on) {
            p->ly = 0u;
            p->dot = 4u; /* DMG first line after LCD on is 452 dots (456 - 4) */
            p->line153_quirk = false;
            p->lcd_just_enabled = true;
            p->mode = GB_PPU_MODE_HBLANK;
            p->stat = (uint8_t)(p->stat & 0xFCu);
            update_stat_irq(gb);
        }
        break;
    }
    case 0xFF41u:
        p->stat = (uint8_t)((p->stat & 0x07u) | (value & 0x78u));
        update_stat_irq(gb);
        break;
    case 0xFF42u: p->scy = value; break;
    case 0xFF43u: p->scx = value; break;
    case 0xFF44u: /* LY is read-only */ break;
    case 0xFF45u:
        p->lyc = value;
        update_stat_irq(gb);
        break;
    case 0xFF47u: p->bgp = value; break;
    case 0xFF48u: p->obp0 = value; break;
    case 0xFF49u: p->obp1 = value; break;
    case 0xFF4Au: p->wy = value; break;
    case 0xFF4Bu: p->wx = value; break;
    default: break;
    }
}

bool gb_ppu_vram_accessible(const GbPpu *p) {
    if (!lcd_enabled(p)) {
        return true;
    }
    return p->mode != GB_PPU_MODE_DRAW;
}

bool gb_ppu_oam_accessible(const GbPpu *p) {
    if (!lcd_enabled(p)) {
        return true;
    }
    return p->mode == GB_PPU_MODE_HBLANK || p->mode == GB_PPU_MODE_VBLANK;
}
