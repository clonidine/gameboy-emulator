#ifndef DMGCORE_PLATFORM_UI_H
#define DMGCORE_PLATFORM_UI_H

#include "config.h"
#include "gb.h"

#include <SDL.h>
#include <stdbool.h>

typedef enum UiCommand {
    UI_CMD_NONE = 0,
    UI_CMD_OPEN_ROM,
    UI_CMD_OPEN_BOOT_ROM,
    UI_CMD_UNLOAD_ROM,
    UI_CMD_SAVE_BATTERY,
    UI_CMD_CAPTURE_COVER,
    UI_CMD_EXIT,

    UI_CMD_PAUSE_TOGGLE,
    UI_CMD_RESET,
    UI_CMD_FAST_FORWARD_TOGGLE,

    UI_CMD_FULLSCREEN_TOGGLE,
    UI_CMD_INTEGER_SCALE_TOGGLE,
    UI_CMD_SETTINGS_DIALOG,
    UI_CMD_HELP_CONTROLS,
    UI_CMD_ABOUT,

    UI_CMD_MUTE_TOGGLE,
    UI_CMD_LAUNCHER_MUSIC_TOGGLE,
    UI_CMD_VOL_UP,
    UI_CMD_VOL_DOWN,
    UI_CMD_CH_MUTE_BASE = 200, /* + 0..3 */

    UI_CMD_SCALE_BASE = 210,   /* + 1..6 */
    UI_CMD_PALETTE_BASE = 220, /* + 0..15 */
    UI_CMD_RECENT_BASE = 240,  /* + 0..7 */
    UI_CMD_SAVE_SLOT_BASE = 260, /* + 0..9 */
    UI_CMD_LOAD_SLOT_BASE = 280  /* + 0..9 */
} UiCommand;

typedef void (*UiCommandCallback)(void *userdata, UiCommand cmd, int param);
typedef void (*UiConfigChangedCallback)(void *userdata);

bool platform_ui_init(SDL_Window *window, AppConfig *cfg, UiCommandCallback cmd_cb,
                      UiConfigChangedCallback cfg_cb, void *userdata);
void platform_ui_shutdown(void);
void platform_ui_refresh_menu(const AppConfig *cfg, bool rom_loaded, bool paused,
                              bool fast_forward, bool fullscreen);
bool platform_ui_open_rom_dialog(char *out_path, size_t out_size, bool boot_rom);
void platform_ui_show_settings(AppConfig *cfg);
bool platform_ui_is_capturing_input(void);
bool platform_ui_handle_capture_sdl_event(const SDL_Event *ev);
void platform_ui_show_controls_help(const AppConfig *cfg);
void platform_ui_show_about(void);
void platform_ui_show_error(const char *title, const char *message);
void platform_ui_set_menu_visible(bool visible);
void platform_ui_poll_commands(void);

#endif /* DMGCORE_PLATFORM_UI_H */
