#include "platform_ui.h"

bool platform_ui_init(SDL_Window *window, AppConfig *cfg, UiCommandCallback cmd_cb,
                      UiConfigChangedCallback cfg_cb, void *userdata) {
    (void)window; (void)cfg; (void)cmd_cb; (void)cfg_cb; (void)userdata;
    return true;
}
void platform_ui_shutdown(void) {}
void platform_ui_refresh_menu(const AppConfig *cfg, bool rom_loaded, bool paused,
                              bool fast_forward, bool fullscreen) {
    (void)cfg; (void)rom_loaded; (void)paused; (void)fast_forward; (void)fullscreen;
}
bool platform_ui_open_rom_dialog(char *out_path, size_t out_size, bool boot_rom) {
    (void)out_path; (void)out_size; (void)boot_rom;
    return false;
}
void platform_ui_show_settings(AppConfig *cfg) { (void)cfg; }
bool platform_ui_is_capturing_input(void) { return false; }
bool platform_ui_handle_capture_sdl_event(const SDL_Event *ev) { (void)ev; return false; }
void platform_ui_show_controls_help(const AppConfig *cfg) { (void)cfg; }
void platform_ui_show_about(void) {}
void platform_ui_show_error(const char *title, const char *message) { (void)title; (void)message; }
void platform_ui_set_menu_visible(bool visible) { (void)visible; }
void platform_ui_poll_commands(void) {}
