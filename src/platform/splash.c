#include "splash.h"

#include "gb_types.h"

#include <string.h>

typedef struct Glyph5x5 {
    char ch;
    uint8_t rows[5]; /* 5-bit rows, MSB = left pixel */
} Glyph5x5;

static const Glyph5x5 FONT[] = {
    {'A', {0x0E, 0x11, 0x1F, 0x11, 0x11}},
    {'B', {0x1E, 0x11, 0x1E, 0x11, 0x1E}},
    {'C', {0x0E, 0x11, 0x10, 0x11, 0x0E}},
    {'D', {0x1E, 0x11, 0x11, 0x11, 0x1E}},
    {'E', {0x1F, 0x10, 0x1E, 0x10, 0x1F}},
    {'F', {0x1F, 0x10, 0x1E, 0x10, 0x10}},
    {'G', {0x0E, 0x10, 0x17, 0x11, 0x0E}},
    {'H', {0x11, 0x11, 0x1F, 0x11, 0x11}},
    {'I', {0x0E, 0x04, 0x04, 0x04, 0x0E}},
    {'K', {0x11, 0x12, 0x1C, 0x12, 0x11}},
    {'L', {0x10, 0x10, 0x10, 0x10, 0x1F}},
    {'M', {0x11, 0x1B, 0x15, 0x11, 0x11}},
    {'N', {0x11, 0x19, 0x15, 0x13, 0x11}},
    {'O', {0x0E, 0x11, 0x11, 0x11, 0x0E}},
    {'P', {0x1E, 0x11, 0x1E, 0x10, 0x10}},
    {'R', {0x1E, 0x11, 0x1E, 0x12, 0x11}},
    {'S', {0x0F, 0x10, 0x0E, 0x01, 0x1E}},
    {'T', {0x1F, 0x04, 0x04, 0x04, 0x04}},
    {'U', {0x11, 0x11, 0x11, 0x11, 0x0E}},
    {'V', {0x11, 0x11, 0x11, 0x0A, 0x04}},
    {'W', {0x11, 0x11, 0x15, 0x1B, 0x11}},
    {'X', {0x11, 0x0A, 0x04, 0x0A, 0x11}},
    {'Y', {0x11, 0x0A, 0x04, 0x04, 0x04}},
    {'0', {0x0E, 0x13, 0x15, 0x19, 0x0E}},
    {'1', {0x04, 0x0C, 0x04, 0x04, 0x0E}},
    {'+', {0x00, 0x04, 0x0E, 0x04, 0x00}},
    {'-', {0x00, 0x00, 0x0E, 0x00, 0x00}},
    {'.', {0x00, 0x00, 0x00, 0x00, 0x04}},
    {' ', {0x00, 0x00, 0x00, 0x00, 0x00}},
};

static const uint8_t *find_glyph(char ch) {
    for (size_t i = 0; i < sizeof(FONT) / sizeof(FONT[0]); ++i) {
        if (FONT[i].ch == ch) {
            return FONT[i].rows;
        }
    }
    return NULL;
}

static void draw_pixel(uint32_t *fb, int x, int y, uint32_t color) {
    if (x >= 0 && x < GB_SCREEN_W && y >= 0 && y < GB_SCREEN_H) {
        fb[y * GB_SCREEN_W + x] = color;
    }
}

static void draw_rect(uint32_t *fb, int x, int y, int w, int h, uint32_t color) {
    for (int py = y; py < y + h; ++py) {
        for (int px = x; px < x + w; ++px) {
            draw_pixel(fb, px, py, color);
        }
    }
}

static void draw_text(uint32_t *fb, const char *text, int y, int scale, uint32_t color) {
    int len = (int)strlen(text);
    int char_w = 6 * scale;
    int total_w = len * char_w - scale;
    int start_x = (GB_SCREEN_W - total_w) / 2;

    for (int i = 0; i < len; ++i) {
        const uint8_t *rows = find_glyph(text[i]);
        if (!rows) {
            continue;
        }
        int cx = start_x + i * char_w;
        for (int ry = 0; ry < 5; ++ry) {
            for (int rx = 0; rx < 5; ++rx) {
                if ((rows[ry] >> (4 - rx)) & 1u) {
                    draw_rect(fb, cx + rx * scale, y + ry * scale, scale, scale, color);
                }
            }
        }
    }
}

void splash_render(uint32_t *argb_fb, const uint32_t palette[4], uint32_t tick) {
    for (int i = 0; i < GB_SCREEN_W * GB_SCREEN_H; ++i) {
        argb_fb[i] = palette[0];
    }

    /* Subtle retro border */
    draw_rect(argb_fb, 6, 6, GB_SCREEN_W - 12, 2, palette[2]);
    draw_rect(argb_fb, 6, GB_SCREEN_H - 8, GB_SCREEN_W - 12, 2, palette[2]);
    draw_rect(argb_fb, 6, 6, 2, GB_SCREEN_H - 12, palette[2]);
    draw_rect(argb_fb, GB_SCREEN_W - 8, 6, 2, GB_SCREEN_H - 12, palette[2]);

    /* Corner pixels */
    draw_rect(argb_fb, 10, 10, 3, 3, palette[3]);
    draw_rect(argb_fb, GB_SCREEN_W - 13, 10, 3, 3, palette[3]);
    draw_rect(argb_fb, 10, GB_SCREEN_H - 13, 3, 3, palette[3]);
    draw_rect(argb_fb, GB_SCREEN_W - 13, GB_SCREEN_H - 13, 3, 3, palette[3]);

    /* Gentle slide-in title on launch */
    int title_y = 34;
    if (tick < 30u) {
        title_y = (int)tick - 4 + 8;
        if (title_y > 34) title_y = 34;
    }

    draw_text(argb_fb, "DMGCORE", title_y + 1, 2, palette[1]);
    draw_text(argb_fb, "DMGCORE", title_y, 2, palette[3]);
    draw_text(argb_fb, "DMG-01 EMULATOR", 54, 1, palette[2]);

    /* Divider bar */
    draw_rect(argb_fb, 28, 66, GB_SCREEN_W - 56, 1, palette[2]);

    draw_text(argb_fb, "CTRL+O OPEN ROM", 80, 1, palette[3]);
    draw_text(argb_fb, "OR DROP .GB FILE", 92, 1, palette[2]);

    if (((tick / 35u) & 1u) == 0u) {
        draw_text(argb_fb, "READY", 116, 1, palette[3]);
    }
}
