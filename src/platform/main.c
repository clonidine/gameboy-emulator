#include "audio_sdl.h"
#include "config.h"
#include "gb.h"
#include "input.h"
#include "launcher.h"
#include "launcher_covers.h"
#include "launcher_music.h"
#include "platform_ui.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
static void ensure_dir(const char *path) {
    CreateDirectoryA(path, NULL);
}
#else
#include <sys/stat.h>
static void ensure_dir(const char *path) {
    mkdir(path, 0755);
}
#endif

typedef struct AppState {
    Gb *gb;
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture *texture;
    SDL_Texture *launcher_texture;
    AudioSdl audio;
    InputState input;
    AppConfig cfg;
    LauncherState launcher;
    LauncherMusic launcher_music;
    CoverCache covers;

    char base_dir[DMGCORE_MAX_PATH];
    char ini_path[DMGCORE_MAX_PATH];
    char saves_dir[DMGCORE_MAX_PATH];
    char current_rom_path[DMGCORE_MAX_PATH];
    char pending_launch_path[DMGCORE_MAX_PATH];
    char status_msg[64];

    bool running;
    bool paused;
    bool fast_forward;
    bool fullscreen;
    int pending_launch_frames;
    uint32_t rom_played_frames;
    uint32_t status_frames;

    /* FPS tracking */
    uint64_t fps_start_counter;
    uint32_t fps_frames;
    double last_fps;
} AppState;

static bool write_argb_bmp(const char *path, const uint32_t *argb, int w, int h) {
    FILE *fp = fopen(path, "wb");
    if (!fp) {
        return false;
    }
    uint32_t row_stride = (uint32_t)(((w * 3) + 3) / 4) * 4u;
    uint32_t img_size = row_stride * (uint32_t)h;
    uint32_t file_size = 54u + img_size;
    uint8_t hdr[54];
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B';
    hdr[1] = 'M';
    hdr[2] = (uint8_t)(file_size & 0xFFu);
    hdr[3] = (uint8_t)((file_size >> 8) & 0xFFu);
    hdr[4] = (uint8_t)((file_size >> 16) & 0xFFu);
    hdr[5] = (uint8_t)((file_size >> 24) & 0xFFu);
    hdr[10] = 54u;
    hdr[14] = 40u;
    hdr[18] = (uint8_t)((uint32_t)w & 0xFFu);
    hdr[19] = (uint8_t)(((uint32_t)w >> 8) & 0xFFu);
    hdr[22] = (uint8_t)((uint32_t)h & 0xFFu);
    hdr[23] = (uint8_t)(((uint32_t)h >> 8) & 0xFFu);
    hdr[26] = 1u;
    hdr[28] = 24u;
    hdr[34] = (uint8_t)(img_size & 0xFFu);
    hdr[35] = (uint8_t)((img_size >> 8) & 0xFFu);
    hdr[36] = (uint8_t)((img_size >> 16) & 0xFFu);
    hdr[37] = (uint8_t)((img_size >> 24) & 0xFFu);

    bool ok = (fwrite(hdr, 1, sizeof(hdr), fp) == sizeof(hdr));
    uint8_t row[LAUNCHER_W * 3 + 4];
    for (int y = h - 1; y >= 0 && ok; --y) {
        memset(row, 0, row_stride);
        for (int x = 0; x < w; ++x) {
            uint32_t px = argb[y * w + x];
            row[x * 3 + 0] = (uint8_t)(px & 0xFFu);
            row[x * 3 + 1] = (uint8_t)((px >> 8) & 0xFFu);
            row[x * 3 + 2] = (uint8_t)((px >> 16) & 0xFFu);
        }
        ok = (fwrite(row, 1, row_stride, fp) == row_stride);
    }
    if (fclose(fp) != 0) {
        ok = false;
    }
    return ok;
}

static void set_status(AppState *app, const char *msg) {
    strncpy(app->status_msg, msg, sizeof(app->status_msg) - 1u);
    app->status_msg[sizeof(app->status_msg) - 1u] = '\0';
    app->status_frames = 150u;
}

static void build_rom_aux_path(const AppState *app, const char *ext, char *out, size_t out_size) {
    const char *base = strrchr(app->current_rom_path, '\\');
    const char *slash = strrchr(app->current_rom_path, '/');
    if (slash && (!base || slash > base)) {
        base = slash;
    }
    base = base ? (base + 1) : app->current_rom_path;

    char stem[256];
    strncpy(stem, base, sizeof(stem) - 1u);
    stem[sizeof(stem) - 1u] = '\0';
    char *dot = strrchr(stem, '.');
    if (dot) {
        *dot = '\0';
    }
    snprintf(out, out_size, "%s%s%s", app->saves_dir, stem, ext);
}

static void update_title(AppState *app) {
    char title[512];
    if (app->gb->cart_loaded) {
        const char *name = app->gb->cart.title[0] ? app->gb->cart.title : "ROM";
        if (app->status_frames > 0u && app->status_msg[0] != '\0') {
            snprintf(title, sizeof(title), "DMGCore — %s [%s] | %s | %.1f FPS",
                     name, gb_cart_mbc_name(&app->gb->cart), app->status_msg, app->last_fps);
        } else {
            snprintf(title, sizeof(title), "DMGCore — %s [%s]%s%s | Slot %d | %.1f FPS",
                     name, gb_cart_mbc_name(&app->gb->cart),
                     app->paused ? " [PAUSED]" : "",
                     app->fast_forward ? " [FF]" : "",
                     app->cfg.state_slot,
                     app->last_fps);
        }
    } else {
        snprintf(title, sizeof(title), "DMGCore — Start Screen (%s)",
                 GB_PALETTES[app->cfg.palette_index].name);
    }
    SDL_SetWindowTitle(app->window, title);
}

static void apply_config(AppState *app) {
    if (app->cfg.palette_index >= GB_PALETTE_COUNT) {
        app->cfg.palette_index = 0u;
    }
    gb_set_palette(app->gb, app->cfg.palette_index);
    audio_sdl_set_volume(&app->audio, app->cfg.volume, app->cfg.muted);
    for (uint8_t ch = 0u; ch < 4u; ++ch) {
        bool muted = ((app->cfg.channel_mute_mask >> ch) & 1u) != 0u;
        gb_set_audio_channel_mute(app->gb, ch, muted);
    }
    launcher_music_set_channel_mute_mask(&app->launcher_music, app->cfg.channel_mute_mask);
    if (app->pending_launch_frames == 0) {
        launcher_music_set_enabled(&app->launcher_music, app->cfg.launcher_music);
    }
    app_config_save(&app->cfg, app->ini_path);
    platform_ui_refresh_menu(&app->cfg, app->gb->cart_loaded, app->paused,
                             app->fast_forward, app->fullscreen);
}

static void save_current_battery(AppState *app) {
    if (!app->gb->cart_loaded || !app->gb->cart.has_battery) {
        return;
    }
    ensure_dir(app->saves_dir);
    char sav_path[DMGCORE_MAX_PATH];
    build_rom_aux_path(app, ".sav", sav_path, sizeof(sav_path));
    (void)gb_save_battery(app->gb, sav_path);
}

static void save_current_cover_if_missing(const AppState *app) {
    if (!app->gb->cart_loaded || app->current_rom_path[0] == '\0' ||
        app->rom_played_frames < 180u) {
        return;
    }
    if (!cover_cache_has_file(&app->covers, app->current_rom_path)) {
        (void)cover_cache_save_shade(&app->covers, app->current_rom_path, app->gb->ppu.shade_fb);
    }
}

static void capture_current_cover(AppState *app) {
    if (!app->gb->cart_loaded || app->current_rom_path[0] == '\0') {
        return;
    }
    if (cover_cache_save_shade(&app->covers, app->current_rom_path, app->gb->ppu.shade_fb)) {
        set_status(app, "Cover saved!");
    } else {
        set_status(app, "Cover save failed");
    }
    update_title(app);
}

static void load_rom(AppState *app, const char *path) {
    save_current_battery(app);
    save_current_cover_if_missing(app);
    app->pending_launch_frames = 0;
    app->pending_launch_path[0] = '\0';
    audio_sdl_clear(&app->audio);

    GbResult res = gb_load_rom_file(app->gb, path);
    if (res != GB_OK) {
        char msg[DMGCORE_MAX_PATH + 128];
        snprintf(msg, sizeof(msg), "Could not load ROM:\n%s\n\nReason: %s",
                 path, gb_result_string(res));
        platform_ui_show_error("Failed to Open ROM", msg);
        return;
    }

    strncpy(app->current_rom_path, path, DMGCORE_MAX_PATH - 1u);
    app->current_rom_path[DMGCORE_MAX_PATH - 1u] = '\0';
    app->rom_played_frames = 0u;
    app->status_frames = 0u;

    char sav_path[DMGCORE_MAX_PATH];
    build_rom_aux_path(app, ".sav", sav_path, sizeof(sav_path));
    (void)gb_load_battery(app->gb, sav_path);

    app_config_add_recent(&app->cfg, path);
    app->paused = false;
    apply_config(app);
    update_title(app);
}

static void queue_launcher_rom(AppState *app, const char *path) {
    if (!path || path[0] == '\0') {
        return;
    }
    strncpy(app->pending_launch_path, path, DMGCORE_MAX_PATH - 1u);
    app->pending_launch_path[DMGCORE_MAX_PATH - 1u] = '\0';
    app->pending_launch_frames = 10; /* ~167 ms tactile launch chime */
    launcher_music_set_enabled(&app->launcher_music, false);
    if (app->cfg.launcher_music && !app->cfg.muted) {
        audio_sdl_clear(&app->audio);
        launcher_music_play_sfx(&app->launcher_music, LAUNCHER_SFX_LAUNCH);
    }
}

static void launcher_activate_selected(AppState *app) {
    if (app->pending_launch_frames > 0) {
        return;
    }
    launcher_clamp_selection(&app->launcher, app->covers.count);
    if (app->launcher.selected >= (int)app->covers.count) {
        char path[DMGCORE_MAX_PATH];
        if (platform_ui_open_rom_dialog(path, sizeof(path), false)) {
            load_rom(app, path);
        }
        return;
    }
    const RomMeta *m = &app->covers.items[app->launcher.selected];
    if (!m->exists) {
        char msg[DMGCORE_MAX_PATH + 96];
        snprintf(msg, sizeof(msg), "ROM file not found:\n%s", m->path);
        platform_ui_show_error("Missing ROM", msg);
        return;
    }
    queue_launcher_rom(app, m->path);
}

static void launcher_remove_selected(AppState *app) {
    if (app->launcher.selected < 0 || (size_t)app->launcher.selected >= app->cfg.recent_count) {
        return;
    }
    app_config_remove_recent(&app->cfg, (size_t)app->launcher.selected);
    cover_cache_refresh(&app->covers, &app->cfg, false);
    launcher_clamp_selection(&app->launcher, app->covers.count);
    launcher_music_play_sfx(&app->launcher_music, LAUNCHER_SFX_REMOVE);
    apply_config(app);
}

static void save_state_slot(AppState *app, int slot) {
    if (!app->gb->cart_loaded || slot < 0 || slot > 9) {
        return;
    }
    ensure_dir(app->saves_dir);
    char ext[16];
    snprintf(ext, sizeof(ext), ".s%02d", slot);
    char st_path[DMGCORE_MAX_PATH];
    build_rom_aux_path(app, ext, st_path, sizeof(st_path));
    GbResult res = gb_state_save_file(app->gb, st_path);
    if (res != GB_OK) {
        platform_ui_show_error("Save State Failed", gb_result_string(res));
    } else {
        app->cfg.state_slot = slot;
        platform_ui_refresh_menu(&app->cfg, true, app->paused, app->fast_forward, app->fullscreen);
        update_title(app);
    }
}

static void load_state_slot(AppState *app, int slot) {
    if (!app->gb->cart_loaded || slot < 0 || slot > 9) {
        return;
    }
    char ext[16];
    snprintf(ext, sizeof(ext), ".s%02d", slot);
    char st_path[DMGCORE_MAX_PATH];
    build_rom_aux_path(app, ext, st_path, sizeof(st_path));
    audio_sdl_clear(&app->audio);
    GbResult res = gb_state_load_file(app->gb, st_path);
    if (res != GB_OK) {
        char msg[256];
        snprintf(msg, sizeof(msg), "Could not load state slot %d: %s", slot, gb_result_string(res));
        platform_ui_show_error("Load State Failed", msg);
    } else {
        app->cfg.state_slot = slot;
        platform_ui_refresh_menu(&app->cfg, true, app->paused, app->fast_forward, app->fullscreen);
        update_title(app);
    }
}

static void set_fullscreen(AppState *app, bool fs) {
    app->fullscreen = fs;
    platform_ui_set_menu_visible(!fs);
    SDL_SetWindowFullscreen(app->window, fs ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0u);
    platform_ui_refresh_menu(&app->cfg, app->gb->cart_loaded, app->paused, app->fast_forward, fs);
}

static void set_scale(AppState *app, int scale) {
    if (scale < 1) scale = 1;
    if (scale > 6) scale = 6;
    app->cfg.scale = scale;
    if (!app->fullscreen) {
        SDL_SetWindowSize(app->window, GB_SCREEN_W * scale, GB_SCREEN_H * scale);
        SDL_SetWindowPosition(app->window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    }
    apply_config(app);
}

static void on_ui_command(void *ud, UiCommand cmd, int param) {
    AppState *app = (AppState *)ud;
    if (cmd == UI_CMD_OPEN_ROM) {
        char path[DMGCORE_MAX_PATH];
        if (platform_ui_open_rom_dialog(path, sizeof(path), false)) {
            load_rom(app, path);
        }
    } else if (cmd == UI_CMD_OPEN_BOOT_ROM) {
        char path[DMGCORE_MAX_PATH];
        if (platform_ui_open_rom_dialog(path, sizeof(path), true)) {
            GbResult res = gb_load_boot_rom_file(app->gb, path);
            if (res != GB_OK) {
                platform_ui_show_error("Boot ROM Error", gb_result_string(res));
            }
        }
    } else if (cmd == UI_CMD_UNLOAD_ROM) {
        save_current_battery(app);
        save_current_cover_if_missing(app);
        gb_unload_rom(app->gb);
        app->current_rom_path[0] = '\0';
        app->rom_played_frames = 0u;
        app->status_frames = 0u;
        app->paused = false;
        app->pending_launch_frames = 0;
        app->pending_launch_path[0] = '\0';
        cover_cache_refresh(&app->covers, &app->cfg, false);
        launcher_clamp_selection(&app->launcher, app->covers.count);
        audio_sdl_clear(&app->audio);
        launcher_music_restart_intro(&app->launcher_music);
        apply_config(app);
        update_title(app);
    } else if (cmd == UI_CMD_SAVE_BATTERY) {
        save_current_battery(app);
    } else if (cmd == UI_CMD_CAPTURE_COVER) {
        capture_current_cover(app);
    } else if (cmd == UI_CMD_EXIT) {
        app->running = false;
    } else if (cmd == UI_CMD_PAUSE_TOGGLE) {
        if (app->gb->cart_loaded) {
            app->paused = !app->paused;
            if (app->paused) audio_sdl_clear(&app->audio);
            apply_config(app);
            update_title(app);
        }
    } else if (cmd == UI_CMD_RESET) {
        if (app->gb->cart_loaded) {
            audio_sdl_clear(&app->audio);
            gb_reset(app->gb);
            app->paused = false;
            update_title(app);
        }
    } else if (cmd == UI_CMD_FAST_FORWARD_TOGGLE) {
        app->fast_forward = !app->fast_forward;
        apply_config(app);
        update_title(app);
    } else if (cmd == UI_CMD_FULLSCREEN_TOGGLE) {
        set_fullscreen(app, !app->fullscreen);
    } else if (cmd == UI_CMD_INTEGER_SCALE_TOGGLE) {
        app->cfg.integer_scale = !app->cfg.integer_scale;
        apply_config(app);
    } else if (cmd == UI_CMD_MUTE_TOGGLE) {
        app->cfg.muted = !app->cfg.muted;
        apply_config(app);
    } else if (cmd == UI_CMD_LAUNCHER_MUSIC_TOGGLE) {
        if (app->cfg.muted && app->cfg.launcher_music) {
            app->cfg.muted = false;
        } else {
            app->cfg.launcher_music = !app->cfg.launcher_music;
            if (app->cfg.launcher_music) {
                app->cfg.muted = false;
            }
        }
        launcher_music_play_sfx(&app->launcher_music, LAUNCHER_SFX_TOGGLE);
        apply_config(app);
    } else if (cmd == UI_CMD_VOL_UP) {
        app->cfg.volume = app->cfg.volume + 10 > 100 ? 100 : app->cfg.volume + 10;
        app->cfg.muted = false;
        apply_config(app);
    } else if (cmd == UI_CMD_VOL_DOWN) {
        app->cfg.volume = app->cfg.volume - 10 < 0 ? 0 : app->cfg.volume - 10;
        apply_config(app);
    } else if (cmd == UI_CMD_SETTINGS_DIALOG) {
        platform_ui_show_settings(&app->cfg);
    } else if (cmd == UI_CMD_HELP_CONTROLS) {
        platform_ui_show_controls_help(&app->cfg);
    } else if (cmd == UI_CMD_ABOUT) {
        platform_ui_show_about();
    } else if (cmd >= UI_CMD_CH_MUTE_BASE && cmd < UI_CMD_CH_MUTE_BASE + 4) {
        app->cfg.channel_mute_mask ^= (uint8_t)(1u << param);
        apply_config(app);
    } else if (cmd >= UI_CMD_SCALE_BASE + 1 && cmd <= UI_CMD_SCALE_BASE + 6) {
        set_scale(app, param);
    } else if (cmd >= UI_CMD_PALETTE_BASE && cmd < UI_CMD_PALETTE_BASE + (int)GB_PALETTE_COUNT) {
        app->cfg.palette_index = (size_t)param;
        apply_config(app);
        update_title(app);
    } else if (cmd >= UI_CMD_RECENT_BASE && cmd < UI_CMD_RECENT_BASE + DMGCORE_MAX_RECENT) {
        if ((size_t)param < app->cfg.recent_count) {
            load_rom(app, app->cfg.recent_roms[param]);
        }
    } else if (cmd >= UI_CMD_SAVE_SLOT_BASE && cmd < UI_CMD_SAVE_SLOT_BASE + 10) {
        save_state_slot(app, param);
    } else if (cmd >= UI_CMD_LOAD_SLOT_BASE && cmd < UI_CMD_LOAD_SLOT_BASE + 10) {
        load_state_slot(app, param);
    }
}

static void on_config_changed(void *ud) {
    apply_config((AppState *)ud);
}

static SDL_Rect compute_dst_rect(int win_w, int win_h, bool integer_scale) {
    SDL_Rect dst = {0, 0, win_w, win_h};
    if (win_w <= 0 || win_h <= 0) {
        return dst;
    }
    if (integer_scale) {
        int sx = win_w / GB_SCREEN_W;
        int sy = win_h / GB_SCREEN_H;
        int factor = sx < sy ? sx : sy;
        if (factor >= 1) {
            dst.w = GB_SCREEN_W * factor;
            dst.h = GB_SCREEN_H * factor;
            dst.x = (win_w - dst.w) / 2;
            dst.y = (win_h - dst.h) / 2;
            return dst;
        }
    }
    float target_aspect = (float)GB_SCREEN_W / (float)GB_SCREEN_H;
    float win_aspect = (float)win_w / (float)win_h;
    if (win_aspect > target_aspect) {
        dst.h = win_h;
        dst.w = (int)((float)win_h * target_aspect + 0.5f);
        dst.x = (win_w - dst.w) / 2;
        dst.y = 0;
    } else {
        dst.w = win_w;
        dst.h = (int)((float)win_w / target_aspect + 0.5f);
        dst.x = 0;
        dst.y = (win_h - dst.h) / 2;
    }
    return dst;
}

static bool map_window_to_launcher(const AppState *app, int wx, int wy, int *out_lx, int *out_ly) {
    int win_w = 0, win_h = 0;
    SDL_GetWindowSize(app->window, &win_w, &win_h);
    SDL_Rect dst = compute_dst_rect(win_w, win_h, app->cfg.integer_scale);
    if (dst.w <= 0 || dst.h <= 0 || wx < dst.x || wx >= dst.x + dst.w || wy < dst.y ||
        wy >= dst.y + dst.h) {
        return false;
    }
    *out_lx = ((wx - dst.x) * LAUNCHER_W) / dst.w;
    *out_ly = ((wy - dst.y) * LAUNCHER_H) / dst.h;
    return true;
}

int main(int argc, char **argv) {
    AppState *app = (AppState *)calloc(1u, sizeof(*app));
    if (!app) {
        return 1;
    }

    const char *cli_rom = NULL;
    const char *cli_preview_bmp = NULL;
    int cli_scale = 0;
    int cli_palette = -1;
    int cli_volume = -1;
    bool cli_mute = false;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--rom") == 0 && i + 1 < argc) {
            cli_rom = argv[++i];
        } else if (strcmp(argv[i], "--launcher-preview") == 0 && i + 1 < argc) {
            cli_preview_bmp = argv[++i];
        } else if (strcmp(argv[i], "--scale") == 0 && i + 1 < argc) {
            cli_scale = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--palette") == 0 && i + 1 < argc) {
            cli_palette = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--volume") == 0 && i + 1 < argc) {
            cli_volume = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--mute") == 0) {
            cli_mute = true;
        } else if (argv[i][0] != '-' && !cli_rom) {
            cli_rom = argv[i];
        }
    }

    if (SDL_Init(cli_preview_bmp ? SDL_INIT_EVENTS
                                 : (SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER |
                                    SDL_INIT_EVENTS)) != 0) {
        free(app);
        return 1;
    }

    char *sdl_base = SDL_GetBasePath();
    if (sdl_base) {
        strncpy(app->base_dir, sdl_base, DMGCORE_MAX_PATH - 1u);
        SDL_free(sdl_base);
    } else {
        strcpy(app->base_dir, "./");
    }
    snprintf(app->ini_path, sizeof(app->ini_path), "%sdmgcore.ini", app->base_dir);
    snprintf(app->saves_dir, sizeof(app->saves_dir), "%ssaves/", app->base_dir);

    app_config_load(&app->cfg, app->ini_path);
    if (cli_scale >= 1 && cli_scale <= 6) app->cfg.scale = cli_scale;
    if (cli_palette >= 0 && (size_t)cli_palette < GB_PALETTE_COUNT) {
        app->cfg.palette_index = (size_t)cli_palette;
    }
    if (app->cfg.palette_index >= GB_PALETTE_COUNT) app->cfg.palette_index = 0u;
    if (cli_volume >= 0 && cli_volume <= 100) app->cfg.volume = cli_volume;
    if (cli_mute) app->cfg.muted = true;

    app->gb = gb_create();
    if (!app->gb) {
        SDL_Quit();
        free(app);
        return 1;
    }
    gb_set_palette(app->gb, app->cfg.palette_index);
    cover_cache_init(&app->covers, app->saves_dir);
    launcher_init(&app->launcher);
    launcher_music_init(&app->launcher_music, (int)GB_AUDIO_RATE, app->cfg.launcher_music);
    launcher_music_set_channel_mute_mask(&app->launcher_music, app->cfg.channel_mute_mask);

    if (cli_preview_bmp) {
        cover_cache_refresh(&app->covers, &app->cfg, true);
        launcher_clamp_selection(&app->launcher, app->covers.count);
        /* Advance chiptune synth ~1.8s so the live EQ visualizer renders active bars */
        float tmp_lr[512 * 2];
        for (int b = 0; b < 170; ++b) {
            launcher_music_generate(&app->launcher_music, tmp_lr, 512u);
        }
        launcher_render(&app->launcher, &app->covers, &app->launcher_music, app->gb->ppu.palette,
                        GB_PALETTES[app->cfg.palette_index].name, app->cfg.launcher_music,
                        app->cfg.muted, false);
        bool ok = write_argb_bmp(cli_preview_bmp, app->launcher.fb, LAUNCHER_W, LAUNCHER_H);
        gb_destroy(app->gb);
        SDL_Quit();
        free(app);
        return ok ? 0 : 1;
    }

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    app->window = SDL_CreateWindow("DMGCore — Nintendo Game Boy (DMG-01) Emulator",
                                   SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                   GB_SCREEN_W * app->cfg.scale, GB_SCREEN_H * app->cfg.scale,
                                   SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!app->window) {
        gb_destroy(app->gb);
        SDL_Quit();
        free(app);
        return 1;
    }
    SDL_SetWindowMinimumSize(app->window, GB_SCREEN_W, GB_SCREEN_H);

    app->renderer = SDL_CreateRenderer(app->window, -1,
                                       SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!app->renderer) {
        app->renderer = SDL_CreateRenderer(app->window, -1, SDL_RENDERER_SOFTWARE);
    }
    app->texture = SDL_CreateTexture(app->renderer, SDL_PIXELFORMAT_ARGB8888,
                                     SDL_TEXTUREACCESS_STREAMING, GB_SCREEN_W, GB_SCREEN_H);
    app->launcher_texture = SDL_CreateTexture(app->renderer, SDL_PIXELFORMAT_ARGB8888,
                                              SDL_TEXTUREACCESS_STREAMING, LAUNCHER_W, LAUNCHER_H);

    (void)audio_sdl_init(&app->audio, (int)GB_AUDIO_RATE, app->cfg.volume, app->cfg.muted);
    gb_set_audio_callback(app->gb, audio_sdl_push, &app->audio);
    input_init(&app->input);

    platform_ui_init(app->window, &app->cfg, on_ui_command, on_config_changed, app);
    apply_config(app);

    SDL_EventState(SDL_DROPFILE, SDL_ENABLE);

    if (cli_rom) {
        load_rom(app, cli_rom);
    } else {
        cover_cache_refresh(&app->covers, &app->cfg, false);
        launcher_clamp_selection(&app->launcher, app->covers.count);
    }
    update_title(app);

    app->running = true;
    const uint64_t perf_freq = SDL_GetPerformanceFrequency();
    const double frame_period = (double)GB_FRAME_DOTS / (double)GB_CLOCK_HZ; /* ~16.7427 ms */
    uint64_t next_frame_counter = SDL_GetPerformanceCounter();
    app->fps_start_counter = next_frame_counter;
    uint32_t bat_autosave_frames = 0u;

    while (app->running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (platform_ui_handle_capture_sdl_event(&ev)) {
                continue;
            }
            if (ev.type == SDL_QUIT) {
                app->running = false;
            } else if (ev.type == SDL_DROPFILE) {
                if (ev.drop.file) {
                    load_rom(app, ev.drop.file);
                    SDL_free(ev.drop.file);
                }
            } else if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                input_clear(&app->input, app->gb);
            } else if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
                SDL_Keymod mod = ev.key.keysym.mod;
                SDL_Scancode sc = ev.key.keysym.scancode;
                bool ctrl = (mod & KMOD_CTRL) != 0;
                bool alt = (mod & KMOD_ALT) != 0;

                if (ctrl && sc == SDL_SCANCODE_O) {
                    on_ui_command(app, UI_CMD_OPEN_ROM, 0);
                } else if (ctrl && sc == SDL_SCANCODE_P) {
                    on_ui_command(app, UI_CMD_PAUSE_TOGGLE, 0);
                } else if (ctrl && sc == SDL_SCANCODE_R) {
                    on_ui_command(app, UI_CMD_RESET, 0);
                } else if (ctrl && sc == SDL_SCANCODE_COMMA) {
                    on_ui_command(app, UI_CMD_SETTINGS_DIALOG, 0);
                } else if (sc == SDL_SCANCODE_F11 || (alt && sc == SDL_SCANCODE_RETURN)) {
                    set_fullscreen(app, !app->fullscreen);
                } else if (sc == SDL_SCANCODE_ESCAPE && app->fullscreen) {
                    set_fullscreen(app, false);
                } else if (sc == SDL_SCANCODE_F5) {
                    save_state_slot(app, app->cfg.state_slot);
                } else if (sc == SDL_SCANCODE_F9) {
                    load_state_slot(app, app->cfg.state_slot);
                } else if (sc == SDL_SCANCODE_F12) {
                    on_ui_command(app, UI_CMD_CAPTURE_COVER, 0);
                } else if (!app->gb->cart_loaded) {
                    if (sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_W) {
                        launcher_move(&app->launcher, -1, app->covers.count);
                        launcher_music_play_sfx(&app->launcher_music, LAUNCHER_SFX_MOVE);
                    } else if (sc == SDL_SCANCODE_DOWN || sc == SDL_SCANCODE_S) {
                        launcher_move(&app->launcher, 1, app->covers.count);
                        launcher_music_play_sfx(&app->launcher_music, LAUNCHER_SFX_MOVE);
                    } else if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER ||
                               sc == SDL_SCANCODE_X) {
                        launcher_activate_selected(app);
                    } else if (sc == SDL_SCANCODE_O && !ctrl && !alt) {
                        on_ui_command(app, UI_CMD_OPEN_ROM, 0);
                    } else if (sc == SDL_SCANCODE_DELETE || sc == SDL_SCANCODE_BACKSPACE) {
                        launcher_remove_selected(app);
                    } else if (sc == SDL_SCANCODE_P && !ctrl && !alt) {
                        app->cfg.palette_index = (app->cfg.palette_index + 1u) % GB_PALETTE_COUNT;
                        launcher_music_play_sfx(&app->launcher_music, LAUNCHER_SFX_TOGGLE);
                        apply_config(app);
                        update_title(app);
                    } else if (sc == SDL_SCANCODE_M && !ctrl) {
                        on_ui_command(app, UI_CMD_LAUNCHER_MUSIC_TOGGLE, 0);
                    } else if (sc == SDL_SCANCODE_EQUALS || sc == SDL_SCANCODE_KP_PLUS) {
                        on_ui_command(app, UI_CMD_VOL_UP, 0);
                    } else if (sc == SDL_SCANCODE_MINUS || sc == SDL_SCANCODE_KP_MINUS) {
                        on_ui_command(app, UI_CMD_VOL_DOWN, 0);
                    }
                } else if (sc == SDL_SCANCODE_TAB) {
                    on_ui_command(app, UI_CMD_FAST_FORWARD_TOGGLE, 0);
                } else if (sc == SDL_SCANCODE_M && !ctrl) {
                    on_ui_command(app, UI_CMD_MUTE_TOGGLE, 0);
                } else if (sc == SDL_SCANCODE_EQUALS || sc == SDL_SCANCODE_KP_PLUS) {
                    on_ui_command(app, UI_CMD_VOL_UP, 0);
                } else if (sc == SDL_SCANCODE_MINUS || sc == SDL_SCANCODE_KP_MINUS) {
                    on_ui_command(app, UI_CMD_VOL_DOWN, 0);
                } else if (!ctrl && !alt && sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_0) {
                    int slot = (sc == SDL_SCANCODE_0) ? 0 : (int)(sc - SDL_SCANCODE_1 + 1);
                    app->cfg.state_slot = slot;
                    apply_config(app);
                    update_title(app);
                } else {
                    input_handle_event(&app->input, &app->cfg, app->gb, &ev);
                }
            } else if (!app->gb->cart_loaded && ev.type == SDL_MOUSEMOTION) {
                int lx = 0, ly = 0;
                if (map_window_to_launcher(app, ev.motion.x, ev.motion.y, &lx, &ly)) {
                    int row = -1;
                    LauncherAction act = launcher_hit_test(&app->launcher, app->covers.count, lx, ly, &row);
                    app->launcher.hover_row = row;
                    app->launcher.hover_play = (act == LAUNCHER_ACT_LAUNCH_SELECTED);
                    app->launcher.hover_music = (act == LAUNCHER_ACT_TOGGLE_MUSIC);
                } else {
                    app->launcher.hover_row = -1;
                    app->launcher.hover_play = false;
                    app->launcher.hover_music = false;
                }
            } else if (!app->gb->cart_loaded && ev.type == SDL_MOUSEBUTTONDOWN &&
                       ev.button.button == SDL_BUTTON_LEFT) {
                int lx = 0, ly = 0;
                if (map_window_to_launcher(app, ev.button.x, ev.button.y, &lx, &ly)) {
                    int row = -1;
                    LauncherAction act = launcher_hit_test(&app->launcher, app->covers.count, lx, ly, &row);
                    if (act == LAUNCHER_ACT_SELECT_ROW && row >= 0) {
                        if (app->launcher.selected != row) {
                            app->launcher.selected = row;
                            launcher_music_play_sfx(&app->launcher_music, LAUNCHER_SFX_MOVE);
                        }
                        if (ev.button.clicks >= 2) {
                            launcher_activate_selected(app);
                        }
                    } else if (act == LAUNCHER_ACT_LAUNCH_SELECTED) {
                        launcher_activate_selected(app);
                    } else if (act == LAUNCHER_ACT_OPEN_ROM) {
                        on_ui_command(app, UI_CMD_OPEN_ROM, 0);
                    } else if (act == LAUNCHER_ACT_TOGGLE_MUSIC) {
                        on_ui_command(app, UI_CMD_LAUNCHER_MUSIC_TOGGLE, 0);
                    } else if (act == LAUNCHER_ACT_CYCLE_PALETTE) {
                        app->cfg.palette_index = (app->cfg.palette_index + 1u) % GB_PALETTE_COUNT;
                        launcher_music_play_sfx(&app->launcher_music, LAUNCHER_SFX_TOGGLE);
                        apply_config(app);
                        update_title(app);
                    }
                }
            } else if (!app->gb->cart_loaded && ev.type == SDL_MOUSEWHEEL) {
                if (ev.wheel.y > 0) {
                    launcher_move(&app->launcher, -1, app->covers.count);
                    launcher_music_play_sfx(&app->launcher_music, LAUNCHER_SFX_MOVE);
                } else if (ev.wheel.y < 0) {
                    launcher_move(&app->launcher, 1, app->covers.count);
                    launcher_music_play_sfx(&app->launcher_music, LAUNCHER_SFX_MOVE);
                }
            } else if (!app->gb->cart_loaded && ev.type == SDL_CONTROLLERBUTTONDOWN) {
                if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_UP) {
                    launcher_move(&app->launcher, -1, app->covers.count);
                    launcher_music_play_sfx(&app->launcher_music, LAUNCHER_SFX_MOVE);
                } else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN) {
                    launcher_move(&app->launcher, 1, app->covers.count);
                    launcher_music_play_sfx(&app->launcher_music, LAUNCHER_SFX_MOVE);
                } else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_A ||
                           ev.cbutton.button == SDL_CONTROLLER_BUTTON_B ||
                           ev.cbutton.button == SDL_CONTROLLER_BUTTON_START) {
                    launcher_activate_selected(app);
                }
            } else {
                input_handle_event(&app->input, &app->cfg, app->gb, &ev);
            }
        }

        platform_ui_poll_commands();

        if (!app->gb->cart_loaded && app->pending_launch_frames > 0) {
            app->pending_launch_frames--;
            if (app->pending_launch_frames == 0 && app->pending_launch_path[0] != '\0') {
                char launch_path[DMGCORE_MAX_PATH];
                strncpy(launch_path, app->pending_launch_path, sizeof(launch_path) - 1u);
                launch_path[sizeof(launch_path) - 1u] = '\0';
                app->pending_launch_path[0] = '\0';
                load_rom(app, launch_path);
            }
        }

        SDL_Texture *active_tex = app->gb->cart_loaded ? app->texture : app->launcher_texture;
        if (!platform_ui_is_capturing_input()) {
            if (app->gb->cart_loaded) {
                if (!app->paused) {
                    int steps = app->fast_forward ? app->cfg.fast_forward_mult : 1;
                    for (int s = 0; s < steps; ++s) {
                        gb_run_frame(app->gb);
                        app->rom_played_frames++;
                    }
                    bat_autosave_frames++;
                    /* Auto-save dirty battery RAM every ~5 seconds */
                    if (app->gb->cart.ram_dirty && bat_autosave_frames >= 300u) {
                        save_current_battery(app);
                        bat_autosave_frames = 0u;
                    }
                }
                if (app->status_frames > 0u) {
                    app->status_frames--;
                    if (app->status_frames == 0u) {
                        update_title(app);
                    }
                }
                SDL_UpdateTexture(app->texture, NULL, gb_get_framebuffer(app->gb),
                                  GB_SCREEN_W * (int)sizeof(uint32_t));
                active_tex = app->texture;
            } else {
                /* Generate at most one uncached cover per frame after initial paint */
                if (app->launcher.tick >= 2u && app->pending_launch_frames == 0) {
                    for (size_t i = 0; i < app->covers.count; ++i) {
                        if (!app->covers.items[i].checked_cover && app->covers.items[i].exists) {
                            cover_cache_ensure_one(&app->covers, i);
                            break;
                        }
                    }
                }

                /* Stream launcher chiptune music / SFX chunks into SDL ring buffer */
                while (audio_sdl_queued_frames(&app->audio) < 2400u) {
                    float samples_lr[512 * 2];
                    launcher_music_generate(&app->launcher_music, samples_lr, 512u);
                    audio_sdl_push(&app->audio, samples_lr, 512u);
                }

                launcher_render(&app->launcher, &app->covers, &app->launcher_music,
                                app->gb->ppu.palette, GB_PALETTES[app->cfg.palette_index].name,
                                app->cfg.launcher_music, app->cfg.muted,
                                app->input.controller != NULL);
                SDL_UpdateTexture(app->launcher_texture, NULL, app->launcher.fb,
                                  LAUNCHER_W * (int)sizeof(uint32_t));
                active_tex = app->launcher_texture;
            }
        }

        int win_w = 0, win_h = 0;
        SDL_GetRendererOutputSize(app->renderer, &win_w, &win_h);
        SDL_SetRenderDrawColor(app->renderer, 12, 14, 16, 255);
        SDL_RenderClear(app->renderer);
        SDL_Rect dst = compute_dst_rect(win_w, win_h, app->cfg.integer_scale);
        SDL_RenderCopy(app->renderer, active_tex, NULL, &dst);
        SDL_RenderPresent(app->renderer);

        /* FPS readout every ~0.5 s */
        app->fps_frames++;
        uint64_t now = SDL_GetPerformanceCounter();
        double fps_elapsed = (double)(now - app->fps_start_counter) / (double)perf_freq;
        if (fps_elapsed >= 0.5) {
            app->last_fps = (double)app->fps_frames / fps_elapsed;
            app->fps_frames = 0u;
            app->fps_start_counter = now;
            if (app->gb->cart_loaded) {
                update_title(app);
            }
        }

        /* High-res pacing (when not fast-forwarding) */
        if (!app->fast_forward) {
            uint64_t period_ticks = (uint64_t)(frame_period * (double)perf_freq);
            next_frame_counter += period_ticks;
            now = SDL_GetPerformanceCounter();
            if (now < next_frame_counter) {
                double remain_ms = (double)(next_frame_counter - now) * 1000.0 / (double)perf_freq;
                if (remain_ms > 2.0) {
                    SDL_Delay((Uint32)(remain_ms - 1.5));
                }
                while (SDL_GetPerformanceCounter() < next_frame_counter) {
                    /* Short spin for crisp frame timing */
                }
            } else if (now - next_frame_counter > period_ticks * 4u) {
                next_frame_counter = now;
            }
        } else {
            next_frame_counter = SDL_GetPerformanceCounter();
        }
    }

    save_current_battery(app);
    save_current_cover_if_missing(app);
    app_config_save(&app->cfg, app->ini_path);
    platform_ui_shutdown();
    input_shutdown(&app->input);
    audio_sdl_shutdown(&app->audio);
    SDL_DestroyTexture(app->launcher_texture);
    SDL_DestroyTexture(app->texture);
    SDL_DestroyRenderer(app->renderer);
    SDL_DestroyWindow(app->window);
    gb_destroy(app->gb);
    SDL_Quit();
    free(app);
    return 0;
}
