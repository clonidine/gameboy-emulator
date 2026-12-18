#include "launcher_covers.h"

#include "gb.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
static void ensure_dir_c(const char *path) { CreateDirectoryA(path, NULL); }
#else
#include <sys/stat.h>
static void ensure_dir_c(const char *path) { mkdir(path, 0755); }
#endif

static void extract_stem(const char *path, char *out, size_t out_size) {
    const char *base = strrchr(path, '\\');
    const char *slash = strrchr(path, '/');
    if (slash && (!base || slash > base)) {
        base = slash;
    }
    base = base ? (base + 1) : path;
    strncpy(out, base, out_size - 1u);
    out[out_size - 1u] = '\0';
    char *dot = strrchr(out, '.');
    if (dot) {
        *dot = '\0';
    }
}

static bool file_exists(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        return false;
    }
    fclose(fp);
    return true;
}

static const char *mbc_short_name(uint8_t type) {
    switch (type) {
    case 0x00: case 0x08: case 0x09: return "ROM";
    case 0x01: case 0x02: case 0x03: return "MBC1";
    case 0x05: case 0x06:            return "MBC2";
    case 0x0F: case 0x10:            return "MBC3+RTC";
    case 0x11: case 0x12: case 0x13: return "MBC3";
    case 0x19: case 0x1A: case 0x1B: return "MBC5";
    case 0x1C: case 0x1D: case 0x1E: return "MBC5+R";
    default:                         return "GB";
    }
}

static bool type_has_battery(uint8_t type) {
    return type == 0x03 || type == 0x06 || type == 0x09 || type == 0x0F || type == 0x10 ||
           type == 0x13 || type == 0x1B || type == 0x1E;
}

static void inspect_rom_header(RomMeta *meta, const char *saves_dir) {
    const char *base = strrchr(meta->path, '\\');
    const char *slash = strrchr(meta->path, '/');
    if (slash && (!base || slash > base)) {
        base = slash;
    }
    base = base ? (base + 1) : meta->path;
    strncpy(meta->filename, base, sizeof(meta->filename) - 1u);
    meta->filename[sizeof(meta->filename) - 1u] = '\0';

    FILE *fp = fopen(meta->path, "rb");
    if (!fp) {
        meta->exists = false;
        strncpy(meta->title, meta->filename, sizeof(meta->title) - 1u);
        strcpy(meta->mbc, "MISSING");
        return;
    }
    meta->exists = true;

    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    if (sz > 0) {
        meta->rom_kb = (uint32_t)((sz + 1023L) / 1024L);
    }
    fseek(fp, 0, SEEK_SET);

    uint8_t hdr[0x0150];
    size_t n = fread(hdr, 1, sizeof(hdr), fp);
    fclose(fp);

    if (n >= sizeof(hdr)) {
        size_t len = 0u;
        for (size_t i = 0; i < 16u; ++i) {
            uint8_t ch = hdr[0x0134u + i];
            if (ch == 0u || (i == 15u && (ch == 0x80u || ch == 0xC0u))) {
                break;
            }
            meta->title[len++] = (ch >= 0x20u && ch <= 0x7Eu) ? (char)ch : '?';
        }
        meta->title[len] = '\0';
        if (len == 0u) {
            strncpy(meta->title, meta->filename, sizeof(meta->title) - 1u);
        }
        uint8_t ctype = hdr[0x0147u];
        strncpy(meta->mbc, mbc_short_name(ctype), sizeof(meta->mbc) - 1u);
        meta->has_battery = type_has_battery(ctype);
    } else {
        strncpy(meta->title, meta->filename, sizeof(meta->title) - 1u);
        strcpy(meta->mbc, "GB");
    }

    char stem[256];
    extract_stem(meta->path, stem, sizeof(stem));
    char sav_path[DMGCORE_MAX_PATH];
    snprintf(sav_path, sizeof(sav_path), "%s%s.sav", saves_dir, stem);
    meta->has_save_file = file_exists(sav_path);
}

/* Load uncompressed 24-bit or 32-bit BMP and nearest-scale into 160x144 ARGB8888 */
static bool load_bmp_cover(const char *path, uint32_t out_argb[GB_SCREEN_W * GB_SCREEN_H]) {
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        return false;
    }
    uint8_t hdr[54];
    if (fread(hdr, 1, sizeof(hdr), fp) != sizeof(hdr) || hdr[0] != 'B' || hdr[1] != 'M') {
        fclose(fp);
        return false;
    }
    uint32_t data_off = (uint32_t)hdr[10] | ((uint32_t)hdr[11] << 8) | ((uint32_t)hdr[12] << 16) |
                        ((uint32_t)hdr[13] << 24);
    int32_t w = (int32_t)((uint32_t)hdr[18] | ((uint32_t)hdr[19] << 8) | ((uint32_t)hdr[20] << 16) |
                          ((uint32_t)hdr[21] << 24));
    int32_t h = (int32_t)((uint32_t)hdr[22] | ((uint32_t)hdr[23] << 8) | ((uint32_t)hdr[24] << 16) |
                          ((uint32_t)hdr[25] << 24));
    uint16_t bpp = (uint16_t)hdr[28] | ((uint16_t)hdr[29] << 8);
    uint32_t comp = (uint32_t)hdr[30] | ((uint32_t)hdr[31] << 8) | ((uint32_t)hdr[32] << 16) |
                    ((uint32_t)hdr[33] << 24);

    bool top_down = (h < 0);
    if (h < 0) h = -h;
    if (comp != 0u || (bpp != 24u && bpp != 32u) || w <= 0 || h <= 0 || w > 2048 || h > 2048) {
        fclose(fp);
        return false;
    }

    size_t bytes_pp = (size_t)bpp / 8u;
    size_t row_stride = (((size_t)w * bytes_pp + 3u) / 4u) * 4u;
    uint8_t *pixels = (uint8_t *)malloc(row_stride * (size_t)h);
    if (!pixels) {
        fclose(fp);
        return false;
    }
    if (fseek(fp, (long)data_off, SEEK_SET) != 0 ||
        fread(pixels, 1, row_stride * (size_t)h, fp) != row_stride * (size_t)h) {
        free(pixels);
        fclose(fp);
        return false;
    }
    fclose(fp);

    for (int y = 0; y < GB_SCREEN_H; ++y) {
        int sy = (y * h) / GB_SCREEN_H;
        int row_idx = top_down ? sy : (h - 1 - sy);
        const uint8_t *row = pixels + (size_t)row_idx * row_stride;
        for (int x = 0; x < GB_SCREEN_W; ++x) {
            int sx = (x * w) / GB_SCREEN_W;
            const uint8_t *p = row + (size_t)sx * bytes_pp;
            uint8_t b = p[0], g = p[1], r = p[2];
            out_argb[y * GB_SCREEN_W + x] = 0xFF000000u | ((uint32_t)r << 16) |
                                            ((uint32_t)g << 8) | (uint32_t)b;
        }
    }

    free(pixels);
    return true;
}

static bool load_shade_cover(const char *path, uint8_t out_shade[GB_SCREEN_W * GB_SCREEN_H]) {
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        return false;
    }
    /* Magic "DGCV" (4 bytes) + 160*144 shade bytes (23040 bytes) */
    uint8_t magic[4];
    if (fread(magic, 1, 4, fp) != 4 || memcmp(magic, "DGCV", 4) != 0) {
        fclose(fp);
        return false;
    }
    size_t n = fread(out_shade, 1, GB_SCREEN_W * GB_SCREEN_H, fp);
    fclose(fp);
    if (n != GB_SCREEN_W * GB_SCREEN_H) {
        return false;
    }
    for (size_t i = 0; i < GB_SCREEN_W * GB_SCREEN_H; ++i) {
        out_shade[i] &= 3u;
    }
    return true;
}

bool cover_cache_has_file(const CoverCache *cc, const char *rom_path) {
    if (!cc || !rom_path || rom_path[0] == '\0') {
        return false;
    }
    char stem[256];
    extract_stem(rom_path, stem, sizeof(stem));
    char path[DMGCORE_MAX_PATH];
    snprintf(path, sizeof(path), "%s%s.bmp", cc->covers_dir, stem);
    if (file_exists(path)) {
        return true;
    }
    snprintf(path, sizeof(path), "%s%s.cvr", cc->covers_dir, stem);
    return file_exists(path);
}

bool cover_cache_save_shade(const CoverCache *cc, const char *rom_path,
                            const uint8_t shade_fb[GB_SCREEN_W * GB_SCREEN_H]) {
    if (!cc || !rom_path || !shade_fb || rom_path[0] == '\0') {
        return false;
    }
    ensure_dir_c(cc->saves_dir);
    ensure_dir_c(cc->covers_dir);

    char stem[256];
    extract_stem(rom_path, stem, sizeof(stem));
    char path[DMGCORE_MAX_PATH];
    snprintf(path, sizeof(path), "%s%s.cvr", cc->covers_dir, stem);

    FILE *fp = fopen(path, "wb");
    if (!fp) {
        return false;
    }
    bool ok = (fwrite("DGCV", 1, 4, fp) == 4) &&
              (fwrite(shade_fb, 1, GB_SCREEN_W * GB_SCREEN_H, fp) == GB_SCREEN_W * GB_SCREEN_H);
    if (fclose(fp) != 0) {
        ok = false;
    }
    return ok;
}

static uint32_t measure_frame_detail(const uint8_t shade_fb[GB_SCREEN_W * GB_SCREEN_H]) {
    uint32_t hist[4] = {0, 0, 0, 0};
    uint32_t edges = 0u;
    for (int y = 0; y < GB_SCREEN_H; ++y) {
        for (int x = 0; x < GB_SCREEN_W; ++x) {
            uint8_t s = shade_fb[y * GB_SCREEN_W + x] & 3u;
            hist[s]++;
            if (x > 0 && (shade_fb[y * GB_SCREEN_W + x - 1] & 3u) != s) {
                edges++;
            }
        }
    }
    uint32_t distinct = 0u;
    for (int i = 0; i < 4; ++i) {
        if (hist[i] > 64u) distinct++;
    }
    if (distinct < 2u) {
        return 0u;
    }
    return edges + distinct * 500u;
}

static bool generate_preview_cover(const CoverCache *cc, RomMeta *meta) {
    if (!meta->exists) {
        return false;
    }
    Gb *tmp = gb_create();
    if (!tmp) {
        return false;
    }
    if (gb_load_rom_file(tmp, meta->path) != GB_OK) {
        gb_destroy(tmp);
        return false;
    }

    uint32_t best_score = 0u;
    uint8_t best_fb[GB_SCREEN_W * GB_SCREEN_H];
    bool found = false;

    /* Run headless up to ~360 frames (~6s emulated, <0.35s real) to catch title/logo art */
    for (int f = 1; f <= 360; ++f) {
        gb_run_frame(tmp);
        if (f >= 60 && (f % 30) == 0) {
            uint32_t score = measure_frame_detail(tmp->ppu.shade_fb);
            if (score > best_score) {
                best_score = score;
                memcpy(best_fb, tmp->ppu.shade_fb, sizeof(best_fb));
                found = true;
            }
        }
        if (f >= 240 && best_score >= 4000u) {
            break;
        }
    }

    gb_destroy(tmp);

    if (!found || best_score == 0u) {
        return false;
    }
    memcpy(meta->shade_cover, best_fb, sizeof(best_fb));
    meta->has_shade_cover = true;
    (void)cover_cache_save_shade(cc, meta->path, best_fb);
    return true;
}

void cover_cache_init(CoverCache *cc, const char *saves_dir) {
    memset(cc, 0, sizeof(*cc));
    strncpy(cc->saves_dir, saves_dir, sizeof(cc->saves_dir) - 1u);
    snprintf(cc->covers_dir, sizeof(cc->covers_dir), "%scovers/", cc->saves_dir);
}

void cover_cache_ensure_one(CoverCache *cc, size_t index) {
    if (!cc || index >= cc->count) {
        return;
    }
    RomMeta *m = &cc->items[index];
    if (m->checked_cover || !m->exists) {
        return;
    }
    m->checked_cover = true;

    char stem[256];
    extract_stem(m->path, stem, sizeof(stem));

    /* 1. Custom BMP cover in saves/covers/<stem>.bmp takes priority */
    char bmp_path[DMGCORE_MAX_PATH];
    snprintf(bmp_path, sizeof(bmp_path), "%s%s.bmp", cc->covers_dir, stem);
    if (load_bmp_cover(bmp_path, m->argb_cover)) {
        m->has_argb_cover = true;
        return;
    }

    /* 2. Cached raw-shade cover in saves/covers/<stem>.cvr (palette-adaptive!) */
    char cvr_path[DMGCORE_MAX_PATH];
    snprintf(cvr_path, sizeof(cvr_path), "%s%s.cvr", cc->covers_dir, stem);
    if (load_shade_cover(cvr_path, m->shade_cover)) {
        m->has_shade_cover = true;
        return;
    }

    /* 3. Auto-capture title-screen cover cleanly in headless mode */
    (void)generate_preview_cover(cc, m);
}

void cover_cache_refresh(CoverCache *cc, const AppConfig *cfg, bool auto_generate_missing) {
    if (!cc || !cfg) {
        return;
    }
    cc->count = cfg->recent_count;
    for (size_t i = 0; i < cfg->recent_count; ++i) {
        RomMeta *m = &cc->items[i];
        memset(m, 0, sizeof(*m));
        strncpy(m->path, cfg->recent_roms[i], sizeof(m->path) - 1u);
        inspect_rom_header(m, cc->saves_dir);

        if (auto_generate_missing) {
            cover_cache_ensure_one(cc, i);
        } else {
            char stem[256];
            extract_stem(m->path, stem, sizeof(stem));
            char bmp_path[DMGCORE_MAX_PATH];
            char cvr_path[DMGCORE_MAX_PATH];
            snprintf(bmp_path, sizeof(bmp_path), "%s%s.bmp", cc->covers_dir, stem);
            snprintf(cvr_path, sizeof(cvr_path), "%s%s.cvr", cc->covers_dir, stem);
            if (load_bmp_cover(bmp_path, m->argb_cover)) {
                m->has_argb_cover = true;
                m->checked_cover = true;
            } else if (load_shade_cover(cvr_path, m->shade_cover)) {
                m->has_shade_cover = true;
                m->checked_cover = true;
            }
        }
    }
}
