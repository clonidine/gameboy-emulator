#include "launcher.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* Layout constants in 320x288 launcher coordinates */
#define HEADER_H        38
#define LIST_X          8
#define LIST_Y          46
#define LIST_W          174
#define LIST_H          210
#define ROW_START_Y     64
#define ROW_H           20
#define OPEN_BTN_X      14
#define OPEN_BTN_Y      230
#define OPEN_BTN_W      162
#define OPEN_BTN_H      20

#define CARD_X          190
#define CARD_Y          46
#define CARD_W          122
#define CARD_H          210
#define CART_X          201
#define CART_Y          54
#define CART_W          100
#define CART_H          108
#define COVER_X         206
#define COVER_Y         70
#define COVER_W         90
#define COVER_H         81 /* Exact 10:9 DMG aspect ratio! */

#define PLAY_BTN_X      202
#define PLAY_BTN_Y      226
#define PLAY_BTN_W      98
#define PLAY_BTN_H      22

#define MUS_BTN_X       264
#define MUS_BTN_Y       10
#define MUS_BTN_W       48
#define MUS_BTN_H       18

#define PAL_BTN_X       180
#define PAL_BTN_Y       10
#define PAL_BTN_W       34
#define PAL_BTN_H       18

/* Compact 5x5 pixel bitmap font (uppercase + digits + punctuation) */
typedef struct Glyph5 {
    char ch;
    uint8_t rows[5];
} Glyph5;

static const Glyph5 FONT5[] = {
    {'A', {0x0E, 0x11, 0x1F, 0x11, 0x11}}, {'B', {0x1E, 0x11, 0x1E, 0x11, 0x1E}},
    {'C', {0x0E, 0x11, 0x10, 0x11, 0x0E}}, {'D', {0x1E, 0x11, 0x11, 0x11, 0x1E}},
    {'E', {0x1F, 0x10, 0x1E, 0x10, 0x1F}}, {'F', {0x1F, 0x10, 0x1E, 0x10, 0x10}},
    {'G', {0x0E, 0x10, 0x17, 0x11, 0x0E}}, {'H', {0x11, 0x11, 0x1F, 0x11, 0x11}},
    {'I', {0x0E, 0x04, 0x04, 0x04, 0x0E}}, {'J', {0x07, 0x02, 0x02, 0x12, 0x0C}},
    {'K', {0x11, 0x12, 0x1C, 0x12, 0x11}}, {'L', {0x10, 0x10, 0x10, 0x10, 0x1F}},
    {'M', {0x11, 0x1B, 0x15, 0x11, 0x11}}, {'N', {0x11, 0x19, 0x15, 0x13, 0x11}},
    {'O', {0x0E, 0x11, 0x11, 0x11, 0x0E}}, {'P', {0x1E, 0x11, 0x1E, 0x10, 0x10}},
    {'Q', {0x0E, 0x11, 0x15, 0x12, 0x0D}}, {'R', {0x1E, 0x11, 0x1E, 0x12, 0x11}},
    {'S', {0x0F, 0x10, 0x0E, 0x01, 0x1E}}, {'T', {0x1F, 0x04, 0x04, 0x04, 0x04}},
    {'U', {0x11, 0x11, 0x11, 0x11, 0x0E}}, {'V', {0x11, 0x11, 0x11, 0x0A, 0x04}},
    {'W', {0x11, 0x11, 0x15, 0x1B, 0x11}}, {'X', {0x11, 0x0A, 0x04, 0x0A, 0x11}},
    {'Y', {0x11, 0x0A, 0x04, 0x04, 0x04}}, {'Z', {0x1F, 0x02, 0x04, 0x08, 0x1F}},
    {'0', {0x0E, 0x13, 0x15, 0x19, 0x0E}}, {'1', {0x04, 0x0C, 0x04, 0x04, 0x0E}},
    {'2', {0x0E, 0x11, 0x06, 0x08, 0x1F}}, {'3', {0x1E, 0x01, 0x0E, 0x01, 0x1E}},
    {'4', {0x12, 0x12, 0x1F, 0x02, 0x02}}, {'5', {0x1F, 0x10, 0x1E, 0x01, 0x1E}},
    {'6', {0x0E, 0x10, 0x1E, 0x11, 0x0E}}, {'7', {0x1F, 0x01, 0x02, 0x04, 0x04}},
    {'8', {0x0E, 0x11, 0x0E, 0x11, 0x0E}}, {'9', {0x0E, 0x11, 0x0F, 0x01, 0x0E}},
    {'+', {0x00, 0x04, 0x0E, 0x04, 0x00}}, {'-', {0x00, 0x00, 0x0E, 0x00, 0x00}},
    {'.', {0x00, 0x00, 0x00, 0x00, 0x04}}, {',', {0x00, 0x00, 0x00, 0x04, 0x08}},
    {':', {0x00, 0x04, 0x00, 0x04, 0x00}}, {'/', {0x01, 0x02, 0x04, 0x08, 0x10}},
    {'!', {0x04, 0x04, 0x04, 0x00, 0x04}}, {'?', {0x0E, 0x01, 0x06, 0x00, 0x04}},
    {'(', {0x02, 0x04, 0x04, 0x04, 0x02}}, {')', {0x08, 0x04, 0x04, 0x04, 0x08}},
    {'[', {0x0E, 0x08, 0x08, 0x08, 0x0E}}, {']', {0x0E, 0x02, 0x02, 0x02, 0x0E}},
    {'>', {0x08, 0x04, 0x02, 0x04, 0x08}}, {'<', {0x02, 0x04, 0x08, 0x04, 0x02}},
    {'_', {0x00, 0x00, 0x00, 0x00, 0x1F}}, {'\'', {0x04, 0x04, 0x00, 0x00, 0x00}},
    {' ', {0x00, 0x00, 0x00, 0x00, 0x00}}
};

static const uint8_t *find_glyph(char raw) {
    char ch = (char)toupper((unsigned char)raw);
    for (size_t i = 0; i < sizeof(FONT5) / sizeof(FONT5[0]); ++i) {
        if (FONT5[i].ch == ch) {
            return FONT5[i].rows;
        }
    }
    return FONT5[sizeof(FONT5) / sizeof(FONT5[0]) - 1u].rows;
}

static void put_px(uint32_t *fb, int x, int y, uint32_t c) {
    if (x >= 0 && x < LAUNCHER_W && y >= 0 && y < LAUNCHER_H) {
        fb[y * LAUNCHER_W + x] = c;
    }
}

static void fill_rect(uint32_t *fb, int x, int y, int w, int h, uint32_t c) {
    for (int py = y; py < y + h; ++py) {
        if (py < 0 || py >= LAUNCHER_H) continue;
        for (int px = x; px < x + w; ++px) {
            if (px < 0 || px >= LAUNCHER_W) continue;
            fb[py * LAUNCHER_W + px] = c;
        }
    }
}

static void stroke_rect(uint32_t *fb, int x, int y, int w, int h, uint32_t c) {
    fill_rect(fb, x, y, w, 1, c);
    fill_rect(fb, x, y + h - 1, w, 1, c);
    fill_rect(fb, x, y, 1, h, c);
    fill_rect(fb, x + w - 1, y, 1, h, c);
}

static void draw_text_ex(uint32_t *fb, const char *text, int x, int y, int scale,
                         uint32_t c, size_t max_chars) {
    int cx = x;
    size_t len = strlen(text);
    if (max_chars > 0u && len > max_chars) {
        len = max_chars;
    }
    for (size_t i = 0; i < len; ++i) {
        const uint8_t *rows = find_glyph(text[i]);
        for (int ry = 0; ry < 5; ++ry) {
            for (int rx = 0; rx < 5; ++rx) {
                if ((rows[ry] >> (4 - rx)) & 1u) {
                    fill_rect(fb, cx + rx * scale, y + ry * scale, scale, scale, c);
                }
            }
        }
        cx += 6 * scale;
    }
}

static void draw_text_centered(uint32_t *fb, const char *text, int cx, int y, int scale,
                               uint32_t c, size_t max_chars) {
    size_t len = strlen(text);
    if (max_chars > 0u && len > max_chars) {
        len = max_chars;
    }
    int total_w = (int)len * 6 * scale - scale;
    draw_text_ex(fb, text, cx - total_w / 2, y, scale, c, max_chars);
}

static void draw_speaker_icon(uint32_t *fb, int x, int y, bool on, uint32_t c) {
    /* Mini 9x7 pixel speaker */
    fill_rect(fb, x, y + 2, 2, 3, c);
    put_px(fb, x + 2, y + 1, c);
    put_px(fb, x + 2, y + 5, c);
    fill_rect(fb, x + 3, y, 1, 7, c);
    if (on) {
        put_px(fb, x + 5, y + 2, c);
        put_px(fb, x + 5, y + 4, c);
        put_px(fb, x + 6, y + 3, c);
        put_px(fb, x + 7, y + 1, c);
        put_px(fb, x + 8, y + 2, c);
        put_px(fb, x + 8, y + 4, c);
        put_px(fb, x + 7, y + 5, c);
    } else {
        put_px(fb, x + 5, y + 1, c);
        put_px(fb, x + 6, y + 2, c);
        put_px(fb, x + 7, y + 3, c);
        put_px(fb, x + 8, y + 4, c);
        put_px(fb, x + 8, y + 1, c);
        put_px(fb, x + 7, y + 2, c);
        put_px(fb, x + 6, y + 3, c);
        put_px(fb, x + 5, y + 4, c);
    }
}

static void draw_scaled_cover(uint32_t *fb, const RomMeta *meta, int dx, int dy, int dw, int dh,
                              const uint32_t palette[4]) {
    if (meta->has_argb_cover) {
        for (int y = 0; y < dh; ++y) {
            int sy = (y * GB_SCREEN_H) / dh;
            for (int x = 0; x < dw; ++x) {
                int sx = (x * GB_SCREEN_W) / dw;
                put_px(fb, dx + x, dy + y, meta->argb_cover[sy * GB_SCREEN_W + sx]);
            }
        }
    } else if (meta->has_shade_cover) {
        /* Box-averaged shade sampling for crisp readable downscaled DMG cover art */
        for (int y = 0; y < dh; ++y) {
            int y0 = (y * GB_SCREEN_H) / dh;
            int y1 = ((y + 1) * GB_SCREEN_H) / dh;
            if (y1 <= y0) y1 = y0 + 1;
            for (int x = 0; x < dw; ++x) {
                int x0 = (x * GB_SCREEN_W) / dw;
                int x1 = ((x + 1) * GB_SCREEN_W) / dw;
                if (x1 <= x0) x1 = x0 + 1;
                uint32_t sum = 0u, cnt = 0u;
                for (int sy = y0; sy < y1 && sy < GB_SCREEN_H; ++sy) {
                    for (int sx = x0; sx < x1 && sx < GB_SCREEN_W; ++sx) {
                        sum += meta->shade_cover[sy * GB_SCREEN_W + sx] & 3u;
                        cnt++;
                    }
                }
                uint8_t shade = (uint8_t)((sum + cnt / 2u) / (cnt ? cnt : 1u));
                if (shade > 3u) shade = 3u;
                put_px(fb, dx + x, dy + y, palette[shade]);
            }
        }
    } else {
        fill_rect(fb, dx, dy, dw, dh, palette[0]);
        stroke_rect(fb, dx + 4, dy + 4, dw - 8, dh - 8, palette[1]);
        draw_text_centered(fb, meta->exists ? "NO COVER" : "MISSING", dx + dw / 2, dy + dh / 2 - 6,
                           1, palette[2], 0);
        if (meta->exists) {
            draw_text_centered(fb, "F12 SNAP", dx + dw / 2, dy + dh / 2 + 4, 1, palette[1], 0);
        }
    }
}

static void draw_mini_cart_icon(uint32_t *fb, int x, int y, const RomMeta *meta, bool inverted,
                                const uint32_t palette[4]) {
    if (meta->has_shade_cover) {
        for (int py = 0; py < 12; ++py) {
            int sy = (py * GB_SCREEN_H) / 12;
            for (int px = 0; px < 14; ++px) {
                int sx = (px * GB_SCREEN_W) / 14;
                uint8_t sh = meta->shade_cover[sy * GB_SCREEN_W + sx] & 3u;
                put_px(fb, x + px, y + py, palette[sh]);
            }
        }
        stroke_rect(fb, x - 1, y - 1, 16, 14, inverted ? palette[0] : palette[3]);
    } else if (meta->has_argb_cover) {
        for (int py = 0; py < 12; ++py) {
            int sy = (py * GB_SCREEN_H) / 12;
            for (int px = 0; px < 14; ++px) {
                int sx = (px * GB_SCREEN_W) / 14;
                put_px(fb, x + px, y + py, meta->argb_cover[sy * GB_SCREEN_W + sx]);
            }
        }
        stroke_rect(fb, x - 1, y - 1, 16, 14, inverted ? palette[0] : palette[3]);
    } else {
        uint32_t fg = inverted ? palette[0] : palette[3];
        uint32_t bg = inverted ? palette[2] : palette[1];
        fill_rect(fb, x + 1, y, 12, 12, bg);
        stroke_rect(fb, x + 1, y, 12, 12, fg);
        fill_rect(fb, x + 3, y + 3, 8, 6, inverted ? palette[3] : palette[0]);
    }
}

void launcher_init(LauncherState *ls) {
    memset(ls, 0, sizeof(*ls));
    ls->selected = 0;
    ls->hover_row = -1;
}

void launcher_clamp_selection(LauncherState *ls, size_t recent_count) {
    int max_sel = (int)recent_count; /* index == recent_count is "+ OPEN ROM..." */
    if (ls->selected < 0) ls->selected = 0;
    if (ls->selected > max_sel) ls->selected = max_sel;
}

void launcher_move(LauncherState *ls, int delta, size_t recent_count) {
    int total = (int)recent_count + 1;
    ls->selected = (ls->selected + delta) % total;
    if (ls->selected < 0) {
        ls->selected += total;
    }
}

static bool pt_in(int x, int y, int rx, int ry, int rw, int rh) {
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

LauncherAction launcher_hit_test(const LauncherState *ls, size_t recent_count, int lx, int ly,
                                 int *out_row) {
    (void)ls;
    if (out_row) *out_row = -1;

    if (pt_in(lx, ly, MUS_BTN_X, MUS_BTN_Y, MUS_BTN_W, MUS_BTN_H)) {
        return LAUNCHER_ACT_TOGGLE_MUSIC;
    }
    if (pt_in(lx, ly, PAL_BTN_X, PAL_BTN_Y, PAL_BTN_W, PAL_BTN_H)) {
        return LAUNCHER_ACT_CYCLE_PALETTE;
    }
    if (pt_in(lx, ly, OPEN_BTN_X, OPEN_BTN_Y, OPEN_BTN_W, OPEN_BTN_H)) {
        if (out_row) *out_row = (int)recent_count;
        return LAUNCHER_ACT_OPEN_ROM;
    }
    if (pt_in(lx, ly, PLAY_BTN_X, PLAY_BTN_Y, PLAY_BTN_W, PLAY_BTN_H)) {
        return LAUNCHER_ACT_LAUNCH_SELECTED;
    }
    for (size_t i = 0; i < recent_count && i < DMGCORE_MAX_RECENT; ++i) {
        int ry = ROW_START_Y + (int)i * ROW_H;
        if (pt_in(lx, ly, LIST_X + 4, ry, LIST_W - 8, ROW_H - 1)) {
            if (out_row) *out_row = (int)i;
            return LAUNCHER_ACT_SELECT_ROW;
        }
    }
    return LAUNCHER_ACT_NONE;
}

void launcher_render(LauncherState *ls, const CoverCache *covers, const LauncherMusic *music,
                     const uint32_t palette[4], const char *palette_name, bool music_enabled,
                     bool muted, bool has_gamepad) {
    (void)palette_name;
    uint32_t *fb = ls->fb;
    uint32_t tick = ls->tick++;

    /* Crisp retro dot-matrix backdrop */
    fill_rect(fb, 0, 0, LAUNCHER_W, LAUNCHER_H, palette[0]);
    for (int y = HEADER_H; y < LAUNCHER_H - 22; y += 8) {
        for (int x = 0; x < LAUNCHER_W; x += 8) {
            put_px(fb, x, y, palette[1]);
        }
    }
    /* Subtle animated scrolling accent shimmer along top divider */
    for (int i = 0; i < 6; ++i) {
        int sx = (int)((tick * 2u + (uint32_t)i * 53u) % LAUNCHER_W);
        int sy = 42 + ((i & 1) * 218);
        fill_rect(fb, sx, sy, 12, 1, palette[1]);
    }

    /* Header bar */
    fill_rect(fb, 0, 0, LAUNCHER_W, HEADER_H, palette[3]);
    fill_rect(fb, 0, HEADER_H, LAUNCHER_W, 2, palette[2]);
    draw_text_ex(fb, "DMGCORE", 14, 15, 2, palette[2], 0);
    draw_text_ex(fb, "DMGCORE", 13, 13, 2, palette[0], 0);

    /* DMG-01 badge */
    fill_rect(fb, 102, 11, 44, 15, palette[2]);
    draw_text_centered(fb, "DMG-01", 124, 16, 1, palette[0], 0);
    if (has_gamepad) {
        fill_rect(fb, 150, 11, 26, 15, palette[1]);
        draw_text_centered(fb, "PAD", 163, 16, 1, palette[3], 0);
    }

    /* Palette quick toggle pill */
    fill_rect(fb, PAL_BTN_X, PAL_BTN_Y, PAL_BTN_W, PAL_BTN_H, palette[2]);
    stroke_rect(fb, PAL_BTN_X, PAL_BTN_Y, PAL_BTN_W, PAL_BTN_H, palette[0]);
    draw_text_centered(fb, "PAL", PAL_BTN_X + PAL_BTN_W / 2, PAL_BTN_Y + 7, 1, palette[0], 0);

    /* Live 4-channel chiptune VU visualizer */
    int eq_x = 222;
    for (int ch = 0; ch < 4; ++ch) {
        float lv = (music && music_enabled && !muted) ? music->eq[ch] : 0.0f;
        int bars = (int)(lv * 8.0f + 0.35f);
        if (bars > 7) bars = 7;
        for (int b = 0; b < 7; ++b) {
            uint32_t col = (b < bars) ? (b >= 5 ? palette[0] : palette[1]) : palette[2];
            fill_rect(fb, eq_x + ch * 9, 26 - b * 3, 6, 2, col);
        }
    }

    /* Music toggle button */
    bool mus_on = music_enabled && !muted;
    uint32_t mus_bg = ls->hover_music ? palette[1] : palette[2];
    uint32_t mus_fg = ls->hover_music ? palette[3] : palette[0];
    fill_rect(fb, MUS_BTN_X, MUS_BTN_Y, MUS_BTN_W, MUS_BTN_H, mus_bg);
    stroke_rect(fb, MUS_BTN_X, MUS_BTN_Y, MUS_BTN_W, MUS_BTN_H, palette[0]);
    draw_speaker_icon(fb, MUS_BTN_X + 6, MUS_BTN_Y + 5, mus_on, mus_fg);
    draw_text_ex(fb, mus_on ? "ON" : "OFF", MUS_BTN_X + 20, MUS_BTN_Y + 7, 1, mus_fg, 0);

    /* Left Panel: Recent ROMs */
    fill_rect(fb, LIST_X, LIST_Y, LIST_W, LIST_H, palette[0]);
    stroke_rect(fb, LIST_X, LIST_Y, LIST_W, LIST_H, palette[3]);
    stroke_rect(fb, LIST_X + 1, LIST_Y + 1, LIST_W - 2, LIST_H - 2, palette[2]);
    fill_rect(fb, LIST_X + 2, LIST_Y + 2, LIST_W - 4, 15, palette[2]);

    char hdr_buf[32];
    snprintf(hdr_buf, sizeof(hdr_buf), "RECENT ROMS (%zu)", covers->count);
    draw_text_ex(fb, hdr_buf, LIST_X + 8, LIST_Y + 7, 1, palette[0], 0);

    if (covers->count == 0u) {
        draw_text_centered(fb, "NO RECENT ROMS", LIST_X + LIST_W / 2, 118, 1, palette[2], 0);
        draw_text_centered(fb, "DROP A .GB FILE", LIST_X + LIST_W / 2, 134, 1, palette[1], 0);
        draw_text_centered(fb, "OR PRESS CTRL+O", LIST_X + LIST_W / 2, 148, 1, palette[1], 0);
    } else {
        for (size_t i = 0; i < covers->count && i < DMGCORE_MAX_RECENT; ++i) {
            const RomMeta *m = &covers->items[i];
            int ry = ROW_START_Y + (int)i * ROW_H;
            bool is_sel = (ls->selected == (int)i);
            bool is_hov = (ls->hover_row == (int)i);

            if (is_sel) {
                fill_rect(fb, LIST_X + 4, ry, LIST_W - 8, ROW_H - 1, palette[3]);
            } else if (is_hov) {
                fill_rect(fb, LIST_X + 4, ry, LIST_W - 8, ROW_H - 1, palette[1]);
            }

            if (is_sel && (((tick / 18u) & 1u) == 0u)) {
                draw_text_ex(fb, ">", LIST_X + 7, ry + 7, 1, palette[0], 0);
            }

            draw_mini_cart_icon(fb, LIST_X + 16, ry + 4, m, is_sel, palette);

            uint32_t tc = is_sel ? palette[0] : palette[3];
            uint32_t sc = is_sel ? palette[1] : palette[2];
            draw_text_ex(fb, m->title, LIST_X + 36, ry + 4, 1, tc, 22u);

            char sub[32];
            if (!m->exists) {
                strcpy(sub, "FILE NOT FOUND");
            } else {
                snprintf(sub, sizeof(sub), "%s %uKB%s", m->mbc, m->rom_kb,
                         m->has_save_file ? " SAV" : (m->has_battery ? " BAT" : ""));
            }
            draw_text_ex(fb, sub, LIST_X + 36, ry + 11, 1, sc, 22u);
        }
    }

    /* + OPEN ROM button */
    bool open_sel = (ls->selected == (int)covers->count);
    bool open_hov = (ls->hover_row == (int)covers->count);
    uint32_t open_bg = open_sel ? palette[3] : (open_hov ? palette[1] : palette[2]);
    uint32_t open_fg = open_hov && !open_sel ? palette[3] : palette[0];
    fill_rect(fb, OPEN_BTN_X, OPEN_BTN_Y, OPEN_BTN_W, OPEN_BTN_H, open_bg);
    stroke_rect(fb, OPEN_BTN_X, OPEN_BTN_Y, OPEN_BTN_W, OPEN_BTN_H, palette[3]);
    draw_text_centered(fb, "+ OPEN ROM... [O]", OPEN_BTN_X + OPEN_BTN_W / 2, OPEN_BTN_Y + 8, 1,
                       open_fg, 0);

    /* Right Panel: Cartridge Cover Preview */
    fill_rect(fb, CARD_X, CARD_Y, CARD_W, CARD_H, palette[0]);
    stroke_rect(fb, CARD_X, CARD_Y, CARD_W, CARD_H, palette[3]);
    stroke_rect(fb, CARD_X + 1, CARD_Y + 1, CARD_W - 2, CARD_H - 2, palette[2]);

    /* Retro Game Boy cartridge silhouette */
    fill_rect(fb, CART_X, CART_Y, CART_W, CART_H, palette[1]);
    stroke_rect(fb, CART_X, CART_Y, CART_W, CART_H, palette[3]);
    /* Classic top grip notch lines */
    for (int gy = CART_Y + 4; gy <= CART_Y + 10; gy += 3) {
        fill_rect(fb, CART_X + 6, gy, CART_W - 12, 1, palette[2]);
    }
    /* Corner cutout hint */
    fill_rect(fb, CART_X + CART_W - 6, CART_Y, 6, 6, palette[0]);
    fill_rect(fb, CART_X + CART_W - 7, CART_Y, 1, 7, palette[3]);
    fill_rect(fb, CART_X + CART_W - 7, CART_Y + 6, 7, 1, palette[3]);

    /* Cover artwork recess */
    stroke_rect(fb, COVER_X - 1, COVER_Y - 1, COVER_W + 2, COVER_H + 2, palette[3]);

    const RomMeta *sel_meta = NULL;
    if (ls->selected >= 0 && (size_t)ls->selected < covers->count) {
        sel_meta = &covers->items[ls->selected];
    }

    if (sel_meta) {
        draw_scaled_cover(fb, sel_meta, COVER_X, COVER_Y, COVER_W, COVER_H, palette);

        /* Title & metadata below cartridge */
        draw_text_centered(fb, sel_meta->title, CARD_X + CARD_W / 2, 169, 1, palette[3], 18u);

        char info_line[32];
        if (!sel_meta->exists) {
            strcpy(info_line, "FILE MISSING");
        } else {
            snprintf(info_line, sizeof(info_line), "%s / %uKB", sel_meta->mbc, sel_meta->rom_kb);
        }
        draw_text_centered(fb, info_line, CARD_X + CARD_W / 2, 184, 1, palette[2], 18u);

        /* Badges */
        if (sel_meta->has_save_file) {
            fill_rect(fb, CARD_X + 32, 198, 58, 13, palette[2]);
            draw_text_centered(fb, "HAS SAVE", CARD_X + CARD_W / 2, 202, 1, palette[0], 0);
        } else if (sel_meta->has_battery) {
            fill_rect(fb, CARD_X + 32, 198, 58, 13, palette[1]);
            draw_text_centered(fb, "BATTERY", CARD_X + CARD_W / 2, 202, 1, palette[3], 0);
        } else {
            fill_rect(fb, CARD_X + 32, 198, 58, 13, palette[1]);
            draw_text_centered(fb, "DMG CART", CARD_X + CARD_W / 2, 202, 1, palette[3], 0);
        }

        /* PLAY button */
        fill_rect(fb, PLAY_BTN_X, PLAY_BTN_Y, PLAY_BTN_W, PLAY_BTN_H,
                  (ls->hover_play || sel_meta->exists) ? palette[3] : palette[1]);
        stroke_rect(fb, PLAY_BTN_X, PLAY_BTN_Y, PLAY_BTN_W, PLAY_BTN_H, palette[3]);
        const char *btn_lbl = sel_meta->exists ? "PLAY [ENTER]" : "UNAVAILABLE";
        draw_text_centered(fb, btn_lbl, PLAY_BTN_X + PLAY_BTN_W / 2, PLAY_BTN_Y + 9, 1,
                           palette[0], 0);
    } else {
        /* Generic DMGCore cart art when "+ OPEN ROM" is selected */
        fill_rect(fb, COVER_X, COVER_Y, COVER_W, COVER_H, palette[0]);
        draw_text_centered(fb, "DMG-01", COVER_X + COVER_W / 2, COVER_Y + 26, 2, palette[2], 0);
        draw_text_centered(fb, "INSERT CART", COVER_X + COVER_W / 2, COVER_Y + 52, 1, palette[3], 0);
        draw_text_centered(fb, "SELECT A ROM", CARD_X + CARD_W / 2, 174, 1, palette[3], 0);
        draw_text_centered(fb, "OR DROP .GB", CARD_X + CARD_W / 2, 188, 1, palette[2], 0);

        fill_rect(fb, PLAY_BTN_X, PLAY_BTN_Y, PLAY_BTN_W, PLAY_BTN_H, palette[3]);
        draw_text_centered(fb, "OPEN [ENTER]", PLAY_BTN_X + PLAY_BTN_W / 2, PLAY_BTN_Y + 9, 1,
                           palette[0], 0);
    }

    /* Footer hotkey bar */
    fill_rect(fb, 0, LAUNCHER_H - 22, LAUNCHER_W, 22, palette[3]);
    fill_rect(fb, 0, LAUNCHER_H - 22, LAUNCHER_W, 2, palette[2]);
    draw_text_centered(fb, "UP/DN:SEL  ENT:PLAY  O:OPEN  DEL:RM  M:BGM  P:PAL",
                       LAUNCHER_W / 2, LAUNCHER_H - 13, 1, palette[0], 0);
}
