#include "audio_sdl.h"
#include "config.h"
#include "gb.h"
#include "input.h"
#include "platform_ui.h"
#include "splash.h"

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
    AudioSdl audio;
    InputState input;
    AppConfig cfg;

    char base_dir[DMGCORE_MAX_PATH];
    char ini_path[DMGCORE_MAX_PATH];
    char saves_dir[DMGCORE_MAX_PATH];
    char current_rom_path[DMGCORE_MAX_PATH];

    bool running;
    bool paused;
    bool fast_forward;
    bool fullscreen;
    uint32_t splash_tick;
    uint32_t splash_fb[GB_SCREEN_W * GB_SCREEN_H];

    /* FPS tracking */
    uint64_t fps_start_counter;
    uint32_t fps_frames;
    double last_fps;
} AppState;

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
        snprintf(title, sizeof(title), "DMGCore — %s [%s]%s%s | Slot %d | %.1f FPS",
                 name, gb_cart_mbc_name(&app->gb->cart),
                 app->paused ? " [PAUSED]" : "",
                 app->fast_forward ? " [FF]" : "",
                 app->cfg.state_slot,
                 app->last_fps);
    } else {
        snprintf(title, sizeof(title), "DMGCore — Nintendo Game Boy (DMG-01) Emulator");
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

static void load_rom(AppState *app, const char *path) {
    save_current_battery(app);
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

    char sav_path[DMGCORE_MAX_PATH];
    build_rom_aux_path(app, ".sav", sav_path, sizeof(sav_path));
    (void)gb_load_battery(app->gb, sav_path);

    app_config_add_recent(&app->cfg, path);
    app->paused = false;
    apply_config(app);
    update_title(app);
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
        gb_unload_rom(app->gb);
        app->current_rom_path[0] = '\0';
        app->paused = false;
        audio_sdl_clear(&app->audio);
        apply_config(app);
        update_title(app);
    } else if (cmd == UI_CMD_SAVE_BATTERY) {
        save_current_battery(app);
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

int main(int argc, char **argv) {
    AppState app;
    memset(&app, 0, sizeof(app));

    const char *cli_rom = NULL;
    int cli_scale = 0;
    int cli_palette = -1;
    int cli_volume = -1;
    bool cli_mute = false;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--rom") == 0 && i + 1 < argc) {
            cli_rom = argv[++i];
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

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) {
        return 1;
    }

    char *sdl_base = SDL_GetBasePath();
    if (sdl_base) {
        strncpy(app.base_dir, sdl_base, DMGCORE_MAX_PATH - 1u);
        SDL_free(sdl_base);
    } else {
        strcpy(app.base_dir, "./");
    }
    snprintf(app.ini_path, sizeof(app.ini_path), "%sdmgcore.ini", app.base_dir);
    snprintf(app.saves_dir, sizeof(app.saves_dir), "%ssaves/", app.base_dir);

    app_config_load(&app.cfg, app.ini_path);
    if (cli_scale >= 1 && cli_scale <= 6) app.cfg.scale = cli_scale;
    if (cli_palette >= 0 && (size_t)cli_palette < GB_PALETTE_COUNT) {
        app.cfg.palette_index = (size_t)cli_palette;
    }
    if (cli_volume >= 0 && cli_volume <= 100) app.cfg.volume = cli_volume;
    if (cli_mute) app.cfg.muted = true;

    app.gb = gb_create();
    if (!app.gb) {
        SDL_Quit();
        return 1;
    }

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    app.window = SDL_CreateWindow("DMGCore — Nintendo Game Boy (DMG-01) Emulator",
                                  SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                  GB_SCREEN_W * app.cfg.scale, GB_SCREEN_H * app.cfg.scale,
                                  SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!app.window) {
        gb_destroy(app.gb);
        SDL_Quit();
        return 1;
    }
    SDL_SetWindowMinimumSize(app.window, GB_SCREEN_W, GB_SCREEN_H);

    app.renderer = SDL_CreateRenderer(app.window, -1,
                                      SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!app.renderer) {
        app.renderer = SDL_CreateRenderer(app.window, -1, SDL_RENDERER_SOFTWARE);
    }
    app.texture = SDL_CreateTexture(app.renderer, SDL_PIXELFORMAT_ARGB8888,
                                    SDL_TEXTUREACCESS_STREAMING, GB_SCREEN_W, GB_SCREEN_H);

    (void)audio_sdl_init(&app.audio, (int)GB_AUDIO_RATE, app.cfg.volume, app.cfg.muted);
    gb_set_audio_callback(app.gb, audio_sdl_push, &app.audio);
    input_init(&app.input);

    platform_ui_init(app.window, &app.cfg, on_ui_command, on_config_changed, &app);
    apply_config(&app);

    SDL_EventState(SDL_DROPFILE, SDL_ENABLE);

    if (cli_rom) {
        load_rom(&app, cli_rom);
    }
    update_title(&app);

    app.running = true;
    const uint64_t perf_freq = SDL_GetPerformanceFrequency();
    const double frame_period = (double)GB_FRAME_DOTS / (double)GB_CLOCK_HZ; /* ~16.7427 ms */
    uint64_t next_frame_counter = SDL_GetPerformanceCounter();
    app.fps_start_counter = next_frame_counter;
    uint32_t bat_autosave_frames = 0u;

    while (app.running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (platform_ui_handle_capture_sdl_event(&ev)) {
                continue;
            }
            if (ev.type == SDL_QUIT) {
                app.running = false;
            } else if (ev.type == SDL_DROPFILE) {
                if (ev.drop.file) {
                    load_rom(&app, ev.drop.file);
                    SDL_free(ev.drop.file);
                }
            } else if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                input_clear(&app.input, app.gb);
            } else if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
                SDL_Keymod mod = ev.key.keysym.mod;
                SDL_Scancode sc = ev.key.keysym.scancode;
                bool ctrl = (mod & KMOD_CTRL) != 0;
                bool alt = (mod & KMOD_ALT) != 0;

                if (ctrl && sc == SDL_SCANCODE_O) {
                    on_ui_command(&app, UI_CMD_OPEN_ROM, 0);
                } else if (ctrl && sc == SDL_SCANCODE_P) {
                    on_ui_command(&app, UI_CMD_PAUSE_TOGGLE, 0);
                } else if (ctrl && sc == SDL_SCANCODE_R) {
                    on_ui_command(&app, UI_CMD_RESET, 0);
                } else if (ctrl && sc == SDL_SCANCODE_COMMA) {
                    on_ui_command(&app, UI_CMD_SETTINGS_DIALOG, 0);
                } else if (sc == SDL_SCANCODE_F11 || (alt && sc == SDL_SCANCODE_RETURN)) {
                    set_fullscreen(&app, !app.fullscreen);
                } else if (sc == SDL_SCANCODE_ESCAPE && app.fullscreen) {
                    set_fullscreen(&app, false);
                } else if (sc == SDL_SCANCODE_F5) {
                    save_state_slot(&app, app.cfg.state_slot);
                } else if (sc == SDL_SCANCODE_F9) {
                    load_state_slot(&app, app.cfg.state_slot);
                } else if (sc == SDL_SCANCODE_TAB) {
                    on_ui_command(&app, UI_CMD_FAST_FORWARD_TOGGLE, 0);
                } else if (sc == SDL_SCANCODE_M && !ctrl) {
                    on_ui_command(&app, UI_CMD_MUTE_TOGGLE, 0);
                } else if (sc == SDL_SCANCODE_EQUALS || sc == SDL_SCANCODE_KP_PLUS) {
                    on_ui_command(&app, UI_CMD_VOL_UP, 0);
                } else if (sc == SDL_SCANCODE_MINUS || sc == SDL_SCANCODE_KP_MINUS) {
                    on_ui_command(&app, UI_CMD_VOL_DOWN, 0);
                } else if (!ctrl && !alt && sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_0) {
                    int slot = (sc == SDL_SCANCODE_0) ? 0 : (int)(sc - SDL_SCANCODE_1 + 1);
                    app.cfg.state_slot = slot;
                    apply_config(&app);
                    update_title(&app);
                } else {
                    input_handle_event(&app.input, &app.cfg, app.gb, &ev);
                }
            } else {
                input_handle_event(&app.input, &app.cfg, app.gb, &ev);
            }
        }

        platform_ui_poll_commands();

        if (!platform_ui_is_capturing_input()) {
            const uint32_t *fb_src = NULL;
            if (app.gb->cart_loaded) {
                if (!app.paused) {
                    int steps = app.fast_forward ? app.cfg.fast_forward_mult : 1;
                    for (int s = 0; s < steps; ++s) {
                        gb_run_frame(app.gb);
                    }
                    bat_autosave_frames++;
                    /* Auto-save dirty battery RAM every ~5 seconds */
                    if (app.gb->cart.ram_dirty && bat_autosave_frames >= 300u) {
                        save_current_battery(&app);
                        bat_autosave_frames = 0u;
                    }
                }
                fb_src = gb_get_framebuffer(app.gb);
            } else {
                splash_render(app.splash_fb, app.gb->ppu.palette, app.splash_tick++);
                fb_src = app.splash_fb;
            }

            SDL_UpdateTexture(app.texture, NULL, fb_src, GB_SCREEN_W * (int)sizeof(uint32_t));
        }

        int win_w = 0, win_h = 0;
        SDL_GetRendererOutputSize(app.renderer, &win_w, &win_h);
        SDL_SetRenderDrawColor(app.renderer, 12, 14, 16, 255);
        SDL_RenderClear(app.renderer);
        SDL_Rect dst = compute_dst_rect(win_w, win_h, app.cfg.integer_scale);
        SDL_RenderCopy(app.renderer, app.texture, NULL, &dst);
        SDL_RenderPresent(app.renderer);

        /* FPS readout every ~0.5 s */
        app.fps_frames++;
        uint64_t now = SDL_GetPerformanceCounter();
        double fps_elapsed = (double)(now - app.fps_start_counter) / (double)perf_freq;
        if (fps_elapsed >= 0.5) {
            app.last_fps = (double)app.fps_frames / fps_elapsed;
            app.fps_frames = 0u;
            app.fps_start_counter = now;
            if (app.gb->cart_loaded) {
                update_title(&app);
            }
        }

        /* High-res pacing (when not fast-forwarding) */
        if (!app.fast_forward) {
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

    save_current_battery(&app);
    app_config_save(&app.cfg, app.ini_path);
    platform_ui_shutdown();
    input_shutdown(&app.input);
    audio_sdl_shutdown(&app.audio);
    SDL_DestroyTexture(app.texture);
    SDL_DestroyRenderer(app.renderer);
    SDL_DestroyWindow(app.window);
    gb_destroy(app.gb);
    SDL_Quit();
    return 0;
}
