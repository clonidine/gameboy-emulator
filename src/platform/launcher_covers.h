#ifndef DMGCORE_LAUNCHER_COVERS_H
#define DMGCORE_LAUNCHER_COVERS_H

#include "config.h"
#include "gb_types.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct RomMeta {
    char path[DMGCORE_MAX_PATH];
    char title[24];
    char filename[64];
    char mbc[16];
    uint32_t rom_kb;
    bool exists;
    bool has_battery;
    bool has_save_file;

    /* Cover art (either palette-tinted DMG shade_fb OR full-color ARGB BMP) */
    bool has_shade_cover;
    uint8_t shade_cover[GB_SCREEN_W * GB_SCREEN_H];
    bool has_argb_cover;
    uint32_t argb_cover[GB_SCREEN_W * GB_SCREEN_H];
    bool checked_cover;
} RomMeta;

typedef struct CoverCache {
    RomMeta items[DMGCORE_MAX_RECENT];
    size_t count;
    char covers_dir[DMGCORE_MAX_PATH];
    char saves_dir[DMGCORE_MAX_PATH];
} CoverCache;

void cover_cache_init(CoverCache *cc, const char *saves_dir);
void cover_cache_refresh(CoverCache *cc, const AppConfig *cfg, bool auto_generate_missing);
bool cover_cache_has_file(const CoverCache *cc, const char *rom_path);
bool cover_cache_save_shade(const CoverCache *cc, const char *rom_path,
                            const uint8_t shade_fb[GB_SCREEN_W * GB_SCREEN_H]);
void cover_cache_ensure_one(CoverCache *cc, size_t index);

#endif /* DMGCORE_LAUNCHER_COVERS_H */
