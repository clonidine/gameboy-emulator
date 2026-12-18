#ifndef DMGCORE_CONFIG_H
#define DMGCORE_CONFIG_H

#include "gb_types.h"

#include <SDL.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DMGCORE_MAX_RECENT 8
#define DMGCORE_MAX_PATH   1024

typedef struct AppConfig {
    int volume;                /* 0..100 */
    bool muted;
    bool launcher_music;
    uint8_t channel_mute_mask; /* bit 0..3 = CH1..CH4 muted */
    size_t palette_index;
    int scale;                 /* 1..8 */
    bool integer_scale;
    int fast_forward_mult;     /* 2..8 */
    int state_slot;            /* 0..9 */

    SDL_Scancode key_map[GB_BTN_COUNT];
    SDL_GameControllerButton pad_map[GB_BTN_COUNT];

    char recent_roms[DMGCORE_MAX_RECENT][DMGCORE_MAX_PATH];
    size_t recent_count;
} AppConfig;

void app_config_defaults(AppConfig *cfg);
void app_config_load(AppConfig *cfg, const char *ini_path);
void app_config_save(const AppConfig *cfg, const char *ini_path);
void app_config_add_recent(AppConfig *cfg, const char *rom_path);
void app_config_remove_recent(AppConfig *cfg, size_t index);

#endif /* DMGCORE_CONFIG_H */
