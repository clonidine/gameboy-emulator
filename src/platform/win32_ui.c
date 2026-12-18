#include "platform_ui.h"

#include "input.h"

#include <SDL_syswm.h>
#include <commctrl.h>
#include <commdlg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#define IDM_FILE_OPEN         1001
#define IDM_FILE_OPEN_BOOT    1002
#define IDM_FILE_UNLOAD       1003
#define IDM_FILE_SAVE_BAT     1004
#define IDM_FILE_EXIT         1005
#define IDM_FILE_CAPTURE_COV  1006
#define IDM_EMU_PAUSE         1101
#define IDM_EMU_RESET         1102
#define IDM_EMU_FF            1103
#define IDM_VIEW_FULLSCREEN   1201
#define IDM_VIEW_INTEGER      1202
#define IDM_VIEW_SCALE_BASE   1210
#define IDM_VIEW_PAL_BASE     1220
#define IDM_AUDIO_MUTE        1301
#define IDM_AUDIO_VOL_UP      1302
#define IDM_AUDIO_VOL_DOWN    1303
#define IDM_AUDIO_LAUNCHER    1304
#define IDM_AUDIO_CH_BASE     1310
#define IDM_SETTINGS          1401
#define IDM_HELP_CONTROLS     1501
#define IDM_HELP_ABOUT        1502
#define IDM_RECENT_BASE       1600
#define IDM_SAVE_SLOT_BASE    1700
#define IDM_LOAD_SLOT_BASE    1720

/* Settings dialog control IDs */
#define IDC_VOL_SLIDER        2001
#define IDC_VOL_LABEL         2002
#define IDC_CHK_MUTE          2003
#define IDC_CHK_INTEGER       2004
#define IDC_COMBO_PALETTE     2005
#define IDC_CHK_CH_BASE       2010 /* + 0..3 */
#define IDC_BTN_KEY_BASE      2020 /* + 0..7 */
#define IDC_BTN_PAD_BASE      2030 /* + 0..7 */
#define IDC_BTN_DEFAULTS      2040
#define IDC_BTN_CLOSE         2041

typedef struct UiState {
    HWND main_hwnd;
    WNDPROC orig_wndproc;
    HMENU menu_bar;
    HMENU saved_menu;
    AppConfig *cfg;
    UiCommandCallback cmd_cb;
    UiConfigChangedCallback cfg_cb;
    void *userdata;

    /* Deferred command queue (so modal actions don't nest inside WndProc) */
    UiCommand pending_cmd;
    int pending_param;

    /* Settings window */
    HWND settings_hwnd;
    int capture_mode; /* 0=none, 1=key, 2=pad */
    int capture_btn;
} UiState;

static UiState g_ui;

static void wide_to_utf8(const wchar_t *src, char *dst, size_t dst_size) {
    if (!src || !dst || dst_size == 0u) {
        return;
    }
    int n = WideCharToMultiByte(CP_UTF8, 0, src, -1, dst, (int)dst_size, NULL, NULL);
    if (n <= 0) {
        dst[0] = '\0';
    }
}

static void utf8_to_wide(const char *src, wchar_t *dst, size_t dst_chars) {
    if (!src || !dst || dst_chars == 0u) {
        return;
    }
    int n = MultiByteToWideChar(CP_UTF8, 0, src, -1, dst, (int)dst_chars);
    if (n <= 0) {
        dst[0] = L'\0';
    }
}

static void queue_cmd(UiCommand cmd, int param) {
    g_ui.pending_cmd = cmd;
    g_ui.pending_param = param;
}

static LRESULT CALLBACK main_subclass_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_COMMAND && HIWORD(wp) == 0) {
        UINT id = LOWORD(wp);
        if (id == IDM_FILE_OPEN) queue_cmd(UI_CMD_OPEN_ROM, 0);
        else if (id == IDM_FILE_OPEN_BOOT) queue_cmd(UI_CMD_OPEN_BOOT_ROM, 0);
        else if (id == IDM_FILE_UNLOAD) queue_cmd(UI_CMD_UNLOAD_ROM, 0);
        else if (id == IDM_FILE_SAVE_BAT) queue_cmd(UI_CMD_SAVE_BATTERY, 0);
        else if (id == IDM_FILE_CAPTURE_COV) queue_cmd(UI_CMD_CAPTURE_COVER, 0);
        else if (id == IDM_FILE_EXIT) queue_cmd(UI_CMD_EXIT, 0);
        else if (id == IDM_EMU_PAUSE) queue_cmd(UI_CMD_PAUSE_TOGGLE, 0);
        else if (id == IDM_EMU_RESET) queue_cmd(UI_CMD_RESET, 0);
        else if (id == IDM_EMU_FF) queue_cmd(UI_CMD_FAST_FORWARD_TOGGLE, 0);
        else if (id == IDM_VIEW_FULLSCREEN) queue_cmd(UI_CMD_FULLSCREEN_TOGGLE, 0);
        else if (id == IDM_VIEW_INTEGER) queue_cmd(UI_CMD_INTEGER_SCALE_TOGGLE, 0);
        else if (id == IDM_AUDIO_MUTE) queue_cmd(UI_CMD_MUTE_TOGGLE, 0);
        else if (id == IDM_AUDIO_LAUNCHER) queue_cmd(UI_CMD_LAUNCHER_MUSIC_TOGGLE, 0);
        else if (id == IDM_AUDIO_VOL_UP) queue_cmd(UI_CMD_VOL_UP, 0);
        else if (id == IDM_AUDIO_VOL_DOWN) queue_cmd(UI_CMD_VOL_DOWN, 0);
        else if (id == IDM_SETTINGS) queue_cmd(UI_CMD_SETTINGS_DIALOG, 0);
        else if (id == IDM_HELP_CONTROLS) queue_cmd(UI_CMD_HELP_CONTROLS, 0);
        else if (id == IDM_HELP_ABOUT) queue_cmd(UI_CMD_ABOUT, 0);
        else if (id >= IDM_VIEW_SCALE_BASE + 1 && id <= IDM_VIEW_SCALE_BASE + 6) {
            queue_cmd((UiCommand)(UI_CMD_SCALE_BASE + (int)(id - IDM_VIEW_SCALE_BASE)),
                      (int)(id - IDM_VIEW_SCALE_BASE));
        } else if (id >= IDM_VIEW_PAL_BASE && id < IDM_VIEW_PAL_BASE + (UINT)GB_PALETTE_COUNT) {
            queue_cmd((UiCommand)(UI_CMD_PALETTE_BASE + (int)(id - IDM_VIEW_PAL_BASE)),
                      (int)(id - IDM_VIEW_PAL_BASE));
        } else if (id >= IDM_AUDIO_CH_BASE && id < IDM_AUDIO_CH_BASE + 4u) {
            queue_cmd((UiCommand)(UI_CMD_CH_MUTE_BASE + (int)(id - IDM_AUDIO_CH_BASE)),
                      (int)(id - IDM_AUDIO_CH_BASE));
        } else if (id >= IDM_RECENT_BASE && id < IDM_RECENT_BASE + DMGCORE_MAX_RECENT) {
            queue_cmd((UiCommand)(UI_CMD_RECENT_BASE + (int)(id - IDM_RECENT_BASE)),
                      (int)(id - IDM_RECENT_BASE));
        } else if (id >= IDM_SAVE_SLOT_BASE && id < IDM_SAVE_SLOT_BASE + 10u) {
            queue_cmd((UiCommand)(UI_CMD_SAVE_SLOT_BASE + (int)(id - IDM_SAVE_SLOT_BASE)),
                      (int)(id - IDM_SAVE_SLOT_BASE));
        } else if (id >= IDM_LOAD_SLOT_BASE && id < IDM_LOAD_SLOT_BASE + 10u) {
            queue_cmd((UiCommand)(UI_CMD_LOAD_SLOT_BASE + (int)(id - IDM_LOAD_SLOT_BASE)),
                      (int)(id - IDM_LOAD_SLOT_BASE));
        }
        return 0;
    }
    return CallWindowProcW(g_ui.orig_wndproc, hwnd, msg, wp, lp);
}

static void settings_sync_controls(HWND dlg) {
    if (!dlg || !g_ui.cfg) {
        return;
    }
    const AppConfig *cfg = g_ui.cfg;
    SendDlgItemMessageW(dlg, IDC_VOL_SLIDER, TBM_SETPOS, TRUE, cfg->volume);
    wchar_t vbuf[32];
    swprintf(vbuf, 32, L"%d%%", cfg->volume);
    SetDlgItemTextW(dlg, IDC_VOL_LABEL, vbuf);
    CheckDlgButton(dlg, IDC_CHK_MUTE, cfg->muted ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dlg, IDC_CHK_INTEGER, cfg->integer_scale ? BST_CHECKED : BST_UNCHECKED);
    SendDlgItemMessageW(dlg, IDC_COMBO_PALETTE, CB_SETCURSEL, (WPARAM)cfg->palette_index, 0);

    for (int ch = 0; ch < 4; ++ch) {
        bool enabled = ((cfg->channel_mute_mask >> ch) & 1u) == 0u;
        CheckDlgButton(dlg, IDC_CHK_CH_BASE + ch, enabled ? BST_CHECKED : BST_UNCHECKED);
    }

    for (int i = 0; i < GB_BTN_COUNT; ++i) {
        wchar_t kb[64], pb[64];
        if (g_ui.capture_mode == 1 && g_ui.capture_btn == i) {
            wcscpy(kb, L"[Press Key...]");
        } else {
            utf8_to_wide(input_key_name(cfg->key_map[i]), kb, 64);
        }
        if (g_ui.capture_mode == 2 && g_ui.capture_btn == i) {
            wcscpy(pb, L"[Press Pad...]");
        } else {
            utf8_to_wide(input_pad_name(cfg->pad_map[i]), pb, 64);
        }
        SetDlgItemTextW(dlg, IDC_BTN_KEY_BASE + i, kb);
        SetDlgItemTextW(dlg, IDC_BTN_PAD_BASE + i, pb);
    }
}

static LRESULT CALLBACK settings_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_HSCROLL:
        if ((HWND)lp == GetDlgItem(hwnd, IDC_VOL_SLIDER) && g_ui.cfg) {
            int pos = (int)SendDlgItemMessageW(hwnd, IDC_VOL_SLIDER, TBM_GETPOS, 0, 0);
            g_ui.cfg->volume = pos;
            wchar_t vbuf[32];
            swprintf(vbuf, 32, L"%d%%", pos);
            SetDlgItemTextW(hwnd, IDC_VOL_LABEL, vbuf);
            if (g_ui.cfg_cb) g_ui.cfg_cb(g_ui.userdata);
        }
        return 0;

    case WM_KEYDOWN:
        if (g_ui.capture_mode == 1 && g_ui.cfg) {
            if (wp == VK_ESCAPE) {
                g_ui.capture_mode = 0;
                settings_sync_controls(hwnd);
                return 0;
            }
            /* Translate Win32 virtual key to SDL scancode */
            UINT scan = (UINT)((lp >> 16) & 0xFFu);
            BOOL ext = (lp & (1L << 24)) != 0;
            SDL_Scancode sc = SDL_SCANCODE_UNKNOWN;
            if (wp == VK_RETURN) sc = SDL_SCANCODE_RETURN;
            else if (wp == VK_SPACE) sc = SDL_SCANCODE_SPACE;
            else if (wp == VK_LEFT) sc = SDL_SCANCODE_LEFT;
            else if (wp == VK_RIGHT) sc = SDL_SCANCODE_RIGHT;
            else if (wp == VK_UP) sc = SDL_SCANCODE_UP;
            else if (wp == VK_DOWN) sc = SDL_SCANCODE_DOWN;
            else if (wp == VK_RSHIFT) sc = SDL_SCANCODE_RSHIFT;
            else if (wp == VK_LSHIFT) sc = SDL_SCANCODE_LSHIFT;
            else if (wp == VK_SHIFT) sc = ext ? SDL_SCANCODE_RSHIFT : (scan == 0x36 ? SDL_SCANCODE_RSHIFT : SDL_SCANCODE_LSHIFT);
            else if (wp >= 'A' && wp <= 'Z') sc = (SDL_Scancode)(SDL_SCANCODE_A + (int)(wp - 'A'));
            else if (wp >= '0' && wp <= '9') sc = (wp == '0') ? SDL_SCANCODE_0 : (SDL_Scancode)(SDL_SCANCODE_1 + (int)(wp - '1'));
            else if (wp == VK_TAB) sc = SDL_SCANCODE_TAB;
            else if (wp == VK_BACK) sc = SDL_SCANCODE_BACKSPACE;
            if (sc != SDL_SCANCODE_UNKNOWN) {
                g_ui.cfg->key_map[g_ui.capture_btn] = sc;
                g_ui.capture_mode = 0;
                settings_sync_controls(hwnd);
                if (g_ui.cfg_cb) g_ui.cfg_cb(g_ui.userdata);
            }
            return 0;
        }
        break;

    case WM_COMMAND: {
        UINT id = LOWORD(wp);
        UINT code = HIWORD(wp);
        if (!g_ui.cfg) break;

        if (id == IDC_CHK_MUTE && code == BN_CLICKED) {
            g_ui.cfg->muted = (IsDlgButtonChecked(hwnd, IDC_CHK_MUTE) == BST_CHECKED);
            if (g_ui.cfg_cb) g_ui.cfg_cb(g_ui.userdata);
        } else if (id == IDC_CHK_INTEGER && code == BN_CLICKED) {
            g_ui.cfg->integer_scale = (IsDlgButtonChecked(hwnd, IDC_CHK_INTEGER) == BST_CHECKED);
            if (g_ui.cfg_cb) g_ui.cfg_cb(g_ui.userdata);
        } else if (id == IDC_COMBO_PALETTE && code == CBN_SELCHANGE) {
            int sel = (int)SendDlgItemMessageW(hwnd, IDC_COMBO_PALETTE, CB_GETCURSEL, 0, 0);
            if (sel >= 0 && (size_t)sel < GB_PALETTE_COUNT) {
                g_ui.cfg->palette_index = (size_t)sel;
                if (g_ui.cfg_cb) g_ui.cfg_cb(g_ui.userdata);
            }
        } else if (id >= IDC_CHK_CH_BASE && id < IDC_CHK_CH_BASE + 4u && code == BN_CLICKED) {
            int ch = (int)(id - IDC_CHK_CH_BASE);
            bool enabled = (IsDlgButtonChecked(hwnd, (int)id) == BST_CHECKED);
            if (enabled) g_ui.cfg->channel_mute_mask &= (uint8_t)(~(1u << ch) & 0x0Fu);
            else g_ui.cfg->channel_mute_mask |= (uint8_t)(1u << ch);
            if (g_ui.cfg_cb) g_ui.cfg_cb(g_ui.userdata);
        } else if (id >= IDC_BTN_KEY_BASE && id < IDC_BTN_KEY_BASE + GB_BTN_COUNT) {
            g_ui.capture_mode = 1;
            g_ui.capture_btn = (int)(id - IDC_BTN_KEY_BASE);
            settings_sync_controls(hwnd);
            SetFocus(hwnd);
        } else if (id >= IDC_BTN_PAD_BASE && id < IDC_BTN_PAD_BASE + GB_BTN_COUNT) {
            g_ui.capture_mode = 2;
            g_ui.capture_btn = (int)(id - IDC_BTN_PAD_BASE);
            settings_sync_controls(hwnd);
            SetFocus(g_ui.main_hwnd);
        } else if (id == IDC_BTN_DEFAULTS) {
            AppConfig def;
            app_config_defaults(&def);
            g_ui.cfg->volume = def.volume;
            g_ui.cfg->muted = def.muted;
            g_ui.cfg->channel_mute_mask = def.channel_mute_mask;
            g_ui.cfg->integer_scale = def.integer_scale;
            memcpy(g_ui.cfg->key_map, def.key_map, sizeof(def.key_map));
            memcpy(g_ui.cfg->pad_map, def.pad_map, sizeof(def.pad_map));
            g_ui.capture_mode = 0;
            settings_sync_controls(hwnd);
            if (g_ui.cfg_cb) g_ui.cfg_cb(g_ui.userdata);
        } else if (id == IDC_BTN_CLOSE) {
            g_ui.capture_mode = 0;
            DestroyWindow(hwnd);
        }
        return 0;
    }

    case WM_CLOSE:
        g_ui.capture_mode = 0;
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        g_ui.settings_hwnd = NULL;
        g_ui.capture_mode = 0;
        return 0;

    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void register_settings_class(void) {
    static bool registered = false;
    if (registered) return;
    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = settings_wndproc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.lpszClassName = L"DMGCoreSettingsWnd";
    RegisterClassW(&wc);
    registered = true;
}

bool platform_ui_init(SDL_Window *window, AppConfig *cfg, UiCommandCallback cmd_cb,
                      UiConfigChangedCallback cfg_cb, void *userdata) {
    memset(&g_ui, 0, sizeof(g_ui));
    g_ui.cfg = cfg;
    g_ui.cmd_cb = cmd_cb;
    g_ui.cfg_cb = cfg_cb;
    g_ui.userdata = userdata;

    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_BAR_CLASSES};
    InitCommonControlsEx(&icc);

    SDL_SysWMinfo wm;
    SDL_VERSION(&wm.version);
    if (!SDL_GetWindowWMInfo(window, &wm)) {
        return false;
    }
    g_ui.main_hwnd = wm.info.win.window;
    g_ui.orig_wndproc = (WNDPROC)SetWindowLongPtrW(g_ui.main_hwnd, GWLP_WNDPROC,
                                                   (LONG_PTR)main_subclass_proc);

    platform_ui_refresh_menu(cfg, false, false, false, false);
    return true;
}

void platform_ui_shutdown(void) {
    if (g_ui.settings_hwnd) {
        DestroyWindow(g_ui.settings_hwnd);
        g_ui.settings_hwnd = NULL;
    }
    if (g_ui.main_hwnd && g_ui.orig_wndproc) {
        SetWindowLongPtrW(g_ui.main_hwnd, GWLP_WNDPROC, (LONG_PTR)g_ui.orig_wndproc);
        g_ui.orig_wndproc = NULL;
    }
    if (g_ui.menu_bar) {
        SetMenu(g_ui.main_hwnd, NULL);
        DestroyMenu(g_ui.menu_bar);
        g_ui.menu_bar = NULL;
        g_ui.saved_menu = NULL;
    }
}

void platform_ui_refresh_menu(const AppConfig *cfg, bool rom_loaded, bool paused,
                              bool fast_forward, bool fullscreen) {
    if (!g_ui.main_hwnd || !cfg) {
        return;
    }

    HMENU bar = CreateMenu();

    /* File */
    HMENU m_file = CreatePopupMenu();
    AppendMenuW(m_file, MF_STRING, IDM_FILE_OPEN, L"&Open ROM...\tCtrl+O");
    AppendMenuW(m_file, MF_STRING, IDM_FILE_OPEN_BOOT, L"Load DMG &Boot ROM...");

    HMENU m_recent = CreatePopupMenu();
    if (cfg->recent_count == 0u) {
        AppendMenuW(m_recent, MF_STRING | MF_GRAYED, 0, L"(Empty)");
    } else {
        for (size_t i = 0; i < cfg->recent_count; ++i) {
            wchar_t wpath[DMGCORE_MAX_PATH];
            utf8_to_wide(cfg->recent_roms[i], wpath, DMGCORE_MAX_PATH);
            const wchar_t *name = wcsrchr(wpath, L'\\');
            if (!name) name = wcsrchr(wpath, L'/');
            name = name ? (name + 1) : wpath;
            AppendMenuW(m_recent, MF_STRING, IDM_RECENT_BASE + i, name);
        }
    }
    AppendMenuW(m_file, MF_POPUP, (UINT_PTR)m_recent, L"&Recent ROMs");
    AppendMenuW(m_file, MF_SEPARATOR, 0, NULL);

    HMENU m_save = CreatePopupMenu();
    HMENU m_load = CreatePopupMenu();
    for (int s = 0; s < 10; ++s) {
        wchar_t label[32];
        swprintf(label, 32, L"Slot &%d%s", s, (s == cfg->state_slot) ? L" (Active)" : L"");
        UINT flags = MF_STRING | (rom_loaded ? 0u : MF_GRAYED);
        AppendMenuW(m_save, flags, IDM_SAVE_SLOT_BASE + (UINT)s, label);
        AppendMenuW(m_load, flags, IDM_LOAD_SLOT_BASE + (UINT)s, label);
    }
    AppendMenuW(m_file, MF_POPUP, (UINT_PTR)m_save, L"&Save State");
    AppendMenuW(m_file, MF_POPUP, (UINT_PTR)m_load, L"&Load State");
    AppendMenuW(m_file, MF_STRING | (rom_loaded ? 0u : MF_GRAYED), IDM_FILE_SAVE_BAT,
                L"Save &Battery RAM Now");
    AppendMenuW(m_file, MF_STRING | (rom_loaded ? 0u : MF_GRAYED), IDM_FILE_CAPTURE_COV,
                L"Save &Cover Screenshot\tF12");
    AppendMenuW(m_file, MF_STRING | (rom_loaded ? 0u : MF_GRAYED), IDM_FILE_UNLOAD, L"&Close ROM");
    AppendMenuW(m_file, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m_file, MF_STRING, IDM_FILE_EXIT, L"E&xit\tAlt+F4");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)m_file, L"&File");

    /* Emulation */
    HMENU m_emu = CreatePopupMenu();
    AppendMenuW(m_emu, MF_STRING | (rom_loaded ? 0u : MF_GRAYED) | (paused ? MF_CHECKED : 0u),
                IDM_EMU_PAUSE, L"&Pause\tCtrl+P");
    AppendMenuW(m_emu, MF_STRING | (rom_loaded ? 0u : MF_GRAYED),
                IDM_EMU_RESET, L"&Reset\tCtrl+R");
    AppendMenuW(m_emu, MF_STRING | (fast_forward ? MF_CHECKED : 0u),
                IDM_EMU_FF, L"&Fast Forward\tTab");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)m_emu, L"&Emulation");

    /* View */
    HMENU m_view = CreatePopupMenu();
    for (int sc = 1; sc <= 6; ++sc) {
        wchar_t label[32];
        swprintf(label, 32, L"&%dx (%dx%d)", sc, GB_SCREEN_W * sc, GB_SCREEN_H * sc);
        AppendMenuW(m_view, MF_STRING | (cfg->scale == sc ? MF_CHECKED : 0u),
                    IDM_VIEW_SCALE_BASE + (UINT)sc, label);
    }
    AppendMenuW(m_view, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m_view, MF_STRING | (cfg->integer_scale ? MF_CHECKED : 0u),
                IDM_VIEW_INTEGER, L"&Integer Scaling");
    AppendMenuW(m_view, MF_STRING | (fullscreen ? MF_CHECKED : 0u),
                IDM_VIEW_FULLSCREEN, L"&Fullscreen\tF11");
    AppendMenuW(m_view, MF_SEPARATOR, 0, NULL);

    HMENU m_pal = CreatePopupMenu();
    for (size_t i = 0; i < GB_PALETTE_COUNT; ++i) {
        wchar_t wname[64];
        utf8_to_wide(GB_PALETTES[i].name, wname, 64);
        AppendMenuW(m_pal, MF_STRING | (cfg->palette_index == i ? MF_CHECKED : 0u),
                    IDM_VIEW_PAL_BASE + (UINT)i, wname);
    }
    AppendMenuW(m_view, MF_POPUP, (UINT_PTR)m_pal, L"DMG &Palette");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)m_view, L"&View");

    /* Audio */
    HMENU m_aud = CreatePopupMenu();
    wchar_t vol_lbl[64];
    swprintf(vol_lbl, 64, L"&Volume: %d%% (Settings...)\tCtrl+,", cfg->volume);
    AppendMenuW(m_aud, MF_STRING, IDM_SETTINGS, vol_lbl);
    AppendMenuW(m_aud, MF_STRING | (cfg->muted ? MF_CHECKED : 0u), IDM_AUDIO_MUTE, L"&Mute\tM");
    AppendMenuW(m_aud, MF_STRING | (cfg->launcher_music ? MF_CHECKED : 0u), IDM_AUDIO_LAUNCHER,
                L"&Launcher Music");
    AppendMenuW(m_aud, MF_STRING, IDM_AUDIO_VOL_UP, L"Volume &Up (+10%)\t+");
    AppendMenuW(m_aud, MF_STRING, IDM_AUDIO_VOL_DOWN, L"Volume &Down (-10%)\t-");
    AppendMenuW(m_aud, MF_SEPARATOR, 0, NULL);
    static const wchar_t *CH_NAMES[4] = {L"CH1 (Pulse + Sweep)", L"CH2 (Pulse)", L"CH3 (Wave)",
                                         L"CH4 (Noise)"};
    for (int ch = 0; ch < 4; ++ch) {
        bool enabled = ((cfg->channel_mute_mask >> ch) & 1u) == 0u;
        AppendMenuW(m_aud, MF_STRING | (enabled ? MF_CHECKED : 0u), IDM_AUDIO_CH_BASE + (UINT)ch,
                    CH_NAMES[ch]);
    }
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)m_aud, L"&Audio");

    /* Options / Input */
    HMENU m_in = CreatePopupMenu();
    AppendMenuW(m_in, MF_STRING, IDM_SETTINGS, L"&Controls & Audio Settings...\tCtrl+,");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)m_in, L"&Input");

    /* Help */
    HMENU m_help = CreatePopupMenu();
    AppendMenuW(m_help, MF_STRING, IDM_HELP_CONTROLS, L"&Controls Quick Reference");
    AppendMenuW(m_help, MF_STRING, IDM_HELP_ABOUT, L"&About DMGCore");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)m_help, L"&Help");

    HMENU old = g_ui.menu_bar;
    g_ui.menu_bar = bar;
    g_ui.saved_menu = bar;
    if (!fullscreen) {
        SetMenu(g_ui.main_hwnd, bar);
        DrawMenuBar(g_ui.main_hwnd);
    }
    if (old) {
        DestroyMenu(old);
    }
}

void platform_ui_set_menu_visible(bool visible) {
    if (!g_ui.main_hwnd) return;
    SetMenu(g_ui.main_hwnd, visible ? g_ui.saved_menu : NULL);
    DrawMenuBar(g_ui.main_hwnd);
}

bool platform_ui_open_rom_dialog(char *out_path, size_t out_size, bool boot_rom) {
    if (!out_path || out_size == 0u) return false;
    wchar_t file_buf[DMGCORE_MAX_PATH];
    file_buf[0] = L'\0';

    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_ui.main_hwnd;
    ofn.lpstrFile = file_buf;
    ofn.nMaxFile = DMGCORE_MAX_PATH;
    ofn.lpstrFilter = boot_rom ? L"DMG Boot ROM (*.bin;*.rom)\0*.bin;*.rom\0All Files (*.*)\0*.*\0"
                               : L"Game Boy ROMs (*.gb;*.gbc;*.bin)\0*.gb;*.gbc;*.bin\0All Files (*.*)\0*.*\0";
    ofn.lpstrTitle = boot_rom ? L"Select DMG-01 Boot ROM (256 bytes)" : L"Open Game Boy ROM";
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;

    if (!GetOpenFileNameW(&ofn)) {
        return false;
    }
    wide_to_utf8(file_buf, out_path, out_size);
    return out_path[0] != '\0';
}

void platform_ui_show_settings(AppConfig *cfg) {
    g_ui.cfg = cfg;
    if (g_ui.settings_hwnd) {
        SetForegroundWindow(g_ui.settings_hwnd);
        return;
    }
    register_settings_class();
    HINSTANCE hinst = GetModuleHandleW(NULL);
    HFONT font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);

    HWND dlg = CreateWindowExW(
        WS_EX_DLGMODALFRAME, L"DMGCoreSettingsWnd", L"DMGCore — Audio, Display & Controls",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
        CW_USEDEFAULT, CW_USEDEFAULT, 440, 470,
        g_ui.main_hwnd, NULL, hinst, NULL);
    if (!dlg) return;
    g_ui.settings_hwnd = dlg;

    HWND h;
    /* Volume */
    h = CreateWindowW(L"STATIC", L"Master Volume:", WS_CHILD | WS_VISIBLE, 16, 16, 95, 20, dlg, NULL, hinst, NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);
    h = CreateWindowW(TRACKBAR_CLASSW, L"", WS_CHILD | WS_VISIBLE | TBS_AUTOTICKS, 115, 12, 210, 28,
                      dlg, (HMENU)(UINT_PTR)IDC_VOL_SLIDER, hinst, NULL);
    SendMessageW(h, TBM_SETRANGE, TRUE, MAKELONG(0, 100));
    SendMessageW(h, TBM_SETTICFREQ, 10, 0);
    h = CreateWindowW(L"STATIC", L"80%", WS_CHILD | WS_VISIBLE, 332, 16, 40, 20, dlg,
                      (HMENU)(UINT_PTR)IDC_VOL_LABEL, hinst, NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);
    h = CreateWindowW(L"BUTTON", L"Mute", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 372, 14, 52, 22,
                      dlg, (HMENU)(UINT_PTR)IDC_CHK_MUTE, hinst, NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);

    /* APU channels */
    static const wchar_t *CH_LBL[4] = {L"CH1", L"CH2", L"CH3", L"CH4"};
    for (int ch = 0; ch < 4; ++ch) {
        h = CreateWindowW(L"BUTTON", CH_LBL[ch], WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                          16 + ch * 65, 48, 56, 22, dlg, (HMENU)(UINT_PTR)(IDC_CHK_CH_BASE + ch),
                          hinst, NULL);
        SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);
    }
    h = CreateWindowW(L"BUTTON", L"Integer Scale", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                      290, 48, 120, 22, dlg, (HMENU)(UINT_PTR)IDC_CHK_INTEGER, hinst, NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);

    /* Palette */
    h = CreateWindowW(L"STATIC", L"Palette:", WS_CHILD | WS_VISIBLE, 16, 82, 70, 20, dlg, NULL, hinst, NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);
    h = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
                      90, 78, 220, 200, dlg, (HMENU)(UINT_PTR)IDC_COMBO_PALETTE, hinst, NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);
    for (size_t i = 0; i < GB_PALETTE_COUNT; ++i) {
        wchar_t wp[64];
        utf8_to_wide(GB_PALETTES[i].name, wp, 64);
        SendMessageW(h, CB_ADDSTRING, 0, (LPARAM)wp);
    }

    /* Controls header */
    h = CreateWindowW(L"STATIC", L"Button", WS_CHILD | WS_VISIBLE, 16, 118, 120, 18, dlg, NULL, hinst, NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);
    h = CreateWindowW(L"STATIC", L"Keyboard Key", WS_CHILD | WS_VISIBLE, 145, 118, 125, 18, dlg, NULL, hinst, NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);
    h = CreateWindowW(L"STATIC", L"Gamepad Button", WS_CHILD | WS_VISIBLE, 280, 118, 125, 18, dlg, NULL, hinst, NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);

    for (int i = 0; i < GB_BTN_COUNT; ++i) {
        int y = 140 + i * 31;
        wchar_t lbl[32];
        utf8_to_wide(input_button_label((GbButton)i), lbl, 32);
        h = CreateWindowW(L"STATIC", lbl, WS_CHILD | WS_VISIBLE, 16, y + 4, 120, 20, dlg, NULL, hinst, NULL);
        SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);
        h = CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 145, y, 125, 25,
                          dlg, (HMENU)(UINT_PTR)(IDC_BTN_KEY_BASE + i), hinst, NULL);
        SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);
        h = CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 280, y, 125, 25,
                          dlg, (HMENU)(UINT_PTR)(IDC_BTN_PAD_BASE + i), hinst, NULL);
        SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);
    }

    h = CreateWindowW(L"BUTTON", L"Reset Defaults", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                      16, 396, 120, 28, dlg, (HMENU)(UINT_PTR)IDC_BTN_DEFAULTS, hinst, NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);
    h = CreateWindowW(L"BUTTON", L"Close", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                      315, 396, 90, 28, dlg, (HMENU)(UINT_PTR)IDC_BTN_CLOSE, hinst, NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);

    settings_sync_controls(dlg);
    ShowWindow(dlg, SW_SHOW);
    UpdateWindow(dlg);
}

bool platform_ui_is_capturing_input(void) {
    return g_ui.capture_mode != 0;
}

bool platform_ui_handle_capture_sdl_event(const SDL_Event *ev) {
    if (g_ui.capture_mode == 2 && ev->type == SDL_CONTROLLERBUTTONDOWN && g_ui.cfg) {
        g_ui.cfg->pad_map[g_ui.capture_btn] = (SDL_GameControllerButton)ev->cbutton.button;
        g_ui.capture_mode = 0;
        settings_sync_controls(g_ui.settings_hwnd);
        if (g_ui.cfg_cb) g_ui.cfg_cb(g_ui.userdata);
        return true;
    }
    return false;
}

void platform_ui_show_controls_help(const AppConfig *cfg) {
    wchar_t buf[1024];
    swprintf(buf, 1024,
             L"Default & Current Controls:\n\n"
             L"  D-Pad: %hs / %hs / %hs / %hs\n"
             L"  A Button: %hs   |   B Button: %hs\n"
             L"  Select: %hs   |   Start: %hs\n\n"
             L"Hotkeys:\n"
             L"  Ctrl+O: Open ROM        Drag & Drop .gb file\n"
             L"  F5 / F9: Quick Save / Load State (Active Slot)\n"
             L"  F12: Save ROM Cover Screenshot for Start Screen\n"
             L"  0-9: Select Save State Slot\n"
             L"  Ctrl+P: Pause/Resume    Ctrl+R: Reset\n"
             L"  Tab: Fast Forward       M / +/-: Mute / Volume\n"
             L"  F11 / Alt+Enter: Fullscreen\n"
             L"  Ctrl+,: Audio & Controls Settings\n\n"
             L"Start Screen:\n"
             L"  Up/Down or Wheel: Select ROM   Enter/Click: Play\n"
             L"  O: Open ROM   Del: Remove   P: Palette   M: Music\n\n"
             L"Any SDL2-compatible gamepad is detected automatically.",
             input_key_name(cfg->key_map[GB_BTN_UP]),
             input_key_name(cfg->key_map[GB_BTN_DOWN]),
             input_key_name(cfg->key_map[GB_BTN_LEFT]),
             input_key_name(cfg->key_map[GB_BTN_RIGHT]),
             input_key_name(cfg->key_map[GB_BTN_A]),
             input_key_name(cfg->key_map[GB_BTN_B]),
             input_key_name(cfg->key_map[GB_BTN_SELECT]),
             input_key_name(cfg->key_map[GB_BTN_START]));
    MessageBoxW(g_ui.main_hwnd, buf, L"DMGCore — Controls", MB_OK | MB_ICONINFORMATION);
}

void platform_ui_show_about(void) {
    MessageBoxW(g_ui.main_hwnd,
                L"DMGCore 0.1.0\n\n"
                L"Nintendo Game Boy (DMG-01) emulator written from scratch in C17.\n"
                L"Uses SDL2 2.32.10 for video, audio, and controller input.\n\n"
                L"License: MIT (SDL2: zlib license).",
                L"About DMGCore", MB_OK | MB_ICONINFORMATION);
}

void platform_ui_show_error(const char *title, const char *message) {
    wchar_t wt[128], wm[1024];
    utf8_to_wide(title ? title : "DMGCore Error", wt, 128);
    utf8_to_wide(message ? message : "Unknown error", wm, 1024);
    MessageBoxW(g_ui.main_hwnd, wm, wt, MB_OK | MB_ICONERROR);
}

void platform_ui_poll_commands(void) {
    if (g_ui.pending_cmd != UI_CMD_NONE && g_ui.cmd_cb) {
        UiCommand cmd = g_ui.pending_cmd;
        int param = g_ui.pending_param;
        g_ui.pending_cmd = UI_CMD_NONE;
        g_ui.pending_param = 0;
        g_ui.cmd_cb(g_ui.userdata, cmd, param);
    }
}
