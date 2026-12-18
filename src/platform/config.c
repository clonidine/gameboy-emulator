#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *BTN_NAMES[GB_BTN_COUNT] = {
    "right", "left", "up", "down", "a", "b", "select", "start"
};

void app_config_defaults(AppConfig *cfg) {
    memset(cfg, 0, sizeof(*cfg));
    cfg->volume = 80;
    cfg->muted = false;
    cfg->launcher_music = true;
    cfg->channel_mute_mask = 0u;
    cfg->palette_index = 0u;
    cfg->scale = 4;
    cfg->integer_scale = false;
    cfg->fast_forward_mult = 4;
    cfg->state_slot = 0;

    cfg->key_map[GB_BTN_RIGHT]  = SDL_SCANCODE_RIGHT;
    cfg->key_map[GB_BTN_LEFT]   = SDL_SCANCODE_LEFT;
    cfg->key_map[GB_BTN_UP]     = SDL_SCANCODE_UP;
    cfg->key_map[GB_BTN_DOWN]   = SDL_SCANCODE_DOWN;
    cfg->key_map[GB_BTN_A]      = SDL_SCANCODE_X;
    cfg->key_map[GB_BTN_B]      = SDL_SCANCODE_Z;
    cfg->key_map[GB_BTN_SELECT] = SDL_SCANCODE_RSHIFT;
    cfg->key_map[GB_BTN_START]  = SDL_SCANCODE_RETURN;

    cfg->pad_map[GB_BTN_RIGHT]  = SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
    cfg->pad_map[GB_BTN_LEFT]   = SDL_CONTROLLER_BUTTON_DPAD_LEFT;
    cfg->pad_map[GB_BTN_UP]     = SDL_CONTROLLER_BUTTON_DPAD_UP;
    cfg->pad_map[GB_BTN_DOWN]   = SDL_CONTROLLER_BUTTON_DPAD_DOWN;
    cfg->pad_map[GB_BTN_A]      = SDL_CONTROLLER_BUTTON_B; /* East / Nintendo A */
    cfg->pad_map[GB_BTN_B]      = SDL_CONTROLLER_BUTTON_A; /* South / Nintendo B */
    cfg->pad_map[GB_BTN_SELECT] = SDL_CONTROLLER_BUTTON_BACK;
    cfg->pad_map[GB_BTN_START]  = SDL_CONTROLLER_BUTTON_START;
}

static void trim_crlf(char *s) {
    size_t n = strlen(s);
    while (n > 0u && (s[n - 1u] == '\n' || s[n - 1u] == '\r')) {
        s[--n] = '\0';
    }
}

void app_config_load(AppConfig *cfg, const char *ini_path) {
    app_config_defaults(cfg);
    if (!ini_path) {
        return;
    }
    FILE *fp = fopen(ini_path, "r");
    if (!fp) {
        return;
    }

    char line[DMGCORE_MAX_PATH + 64];
    while (fgets(line, sizeof(line), fp)) {
        trim_crlf(line);
        if (line[0] == '\0' || line[0] == '#' || line[0] == ';') {
            continue;
        }
        char *eq = strchr(line, '=');
        if (!eq) {
            continue;
        }
        *eq = '\0';
        const char *key = line;
        const char *val = eq + 1;

        if (strcmp(key, "volume") == 0) {
            int v = atoi(val);
            if (v >= 0 && v <= 100) cfg->volume = v;
        } else if (strcmp(key, "muted") == 0) {
            cfg->muted = atoi(val) != 0;
        } else if (strcmp(key, "launcher_music") == 0) {
            cfg->launcher_music = atoi(val) != 0;
        } else if (strcmp(key, "channel_mute_mask") == 0) {
            cfg->channel_mute_mask = (uint8_t)(atoi(val) & 0x0F);
        } else if (strcmp(key, "palette") == 0) {
            cfg->palette_index = (size_t)strtoul(val, NULL, 10);
        } else if (strcmp(key, "scale") == 0) {
            int s = atoi(val);
            if (s >= 1 && s <= 8) cfg->scale = s;
        } else if (strcmp(key, "integer_scale") == 0) {
            cfg->integer_scale = atoi(val) != 0;
        } else if (strcmp(key, "fast_forward_mult") == 0) {
            int m = atoi(val);
            if (m >= 2 && m <= 8) cfg->fast_forward_mult = m;
        } else if (strcmp(key, "state_slot") == 0) {
            int sl = atoi(val);
            if (sl >= 0 && sl <= 9) cfg->state_slot = sl;
        } else if (strncmp(key, "key_", 4) == 0) {
            for (int i = 0; i < GB_BTN_COUNT; ++i) {
                if (strcmp(key + 4, BTN_NAMES[i]) == 0) {
                    int sc = atoi(val);
                    if (sc > 0 && sc < SDL_NUM_SCANCODES) {
                        cfg->key_map[i] = (SDL_Scancode)sc;
                    }
                }
            }
        } else if (strncmp(key, "pad_", 4) == 0) {
            for (int i = 0; i < GB_BTN_COUNT; ++i) {
                if (strcmp(key + 4, BTN_NAMES[i]) == 0) {
                    int bt = atoi(val);
                    if (bt >= 0 && bt < SDL_CONTROLLER_BUTTON_MAX) {
                        cfg->pad_map[i] = (SDL_GameControllerButton)bt;
                    }
                }
            }
        } else if (strncmp(key, "recent_", 7) == 0 && val[0] != '\0') {
            if (cfg->recent_count < DMGCORE_MAX_RECENT) {
                strncpy(cfg->recent_roms[cfg->recent_count], val, DMGCORE_MAX_PATH - 1u);
                cfg->recent_roms[cfg->recent_count][DMGCORE_MAX_PATH - 1u] = '\0';
                cfg->recent_count++;
            }
        }
    }

    fclose(fp);
}

void app_config_save(const AppConfig *cfg, const char *ini_path) {
    if (!cfg || !ini_path) {
        return;
    }
    FILE *fp = fopen(ini_path, "w");
    if (!fp) {
        return;
    }

    fprintf(fp, "# DMGCore portable configuration\n");
    fprintf(fp, "volume=%d\n", cfg->volume);
    fprintf(fp, "muted=%d\n", cfg->muted ? 1 : 0);
    fprintf(fp, "launcher_music=%d\n", cfg->launcher_music ? 1 : 0);
    fprintf(fp, "channel_mute_mask=%u\n", (unsigned)cfg->channel_mute_mask);
    fprintf(fp, "palette=%zu\n", cfg->palette_index);
    fprintf(fp, "scale=%d\n", cfg->scale);
    fprintf(fp, "integer_scale=%d\n", cfg->integer_scale ? 1 : 0);
    fprintf(fp, "fast_forward_mult=%d\n", cfg->fast_forward_mult);
    fprintf(fp, "state_slot=%d\n", cfg->state_slot);

    for (int i = 0; i < GB_BTN_COUNT; ++i) {
        fprintf(fp, "key_%s=%d\n", BTN_NAMES[i], (int)cfg->key_map[i]);
    }
    for (int i = 0; i < GB_BTN_COUNT; ++i) {
        fprintf(fp, "pad_%s=%d\n", BTN_NAMES[i], (int)cfg->pad_map[i]);
    }
    for (size_t i = 0; i < cfg->recent_count; ++i) {
        fprintf(fp, "recent_%zu=%s\n", i, cfg->recent_roms[i]);
    }

    fclose(fp);
}

void app_config_add_recent(AppConfig *cfg, const char *rom_path) {
    if (!cfg || !rom_path || rom_path[0] == '\0') {
        return;
    }
    /* Remove existing duplicate */
    for (size_t i = 0; i < cfg->recent_count; ++i) {
        if (strcmp(cfg->recent_roms[i], rom_path) == 0) {
            for (size_t j = i; j + 1u < cfg->recent_count; ++j) {
                memcpy(cfg->recent_roms[j], cfg->recent_roms[j + 1u], DMGCORE_MAX_PATH);
            }
            cfg->recent_count--;
            break;
        }
    }
    /* Shift down and insert at slot 0 */
    size_t limit = cfg->recent_count < DMGCORE_MAX_RECENT ? cfg->recent_count : (DMGCORE_MAX_RECENT - 1u);
    for (size_t i = limit; i > 0u; --i) {
        memcpy(cfg->recent_roms[i], cfg->recent_roms[i - 1u], DMGCORE_MAX_PATH);
    }
    strncpy(cfg->recent_roms[0], rom_path, DMGCORE_MAX_PATH - 1u);
    cfg->recent_roms[0][DMGCORE_MAX_PATH - 1u] = '\0';
    if (cfg->recent_count < DMGCORE_MAX_RECENT) {
        cfg->recent_count++;
    }
}

void app_config_remove_recent(AppConfig *cfg, size_t index) {
    if (!cfg || index >= cfg->recent_count) {
        return;
    }
    for (size_t i = index; i + 1u < cfg->recent_count; ++i) {
        memcpy(cfg->recent_roms[i], cfg->recent_roms[i + 1u], DMGCORE_MAX_PATH);
    }
    cfg->recent_count--;
    cfg->recent_roms[cfg->recent_count][0] = '\0';
}
