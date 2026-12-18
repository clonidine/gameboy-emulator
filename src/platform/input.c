#include "input.h"

#include <string.h>

static void sync_button(InputState *in, Gb *gb, GbButton btn) {
    bool down = in->key_pressed[btn] || in->pad_pressed[btn];
    if ((int)btn < 4) {
        down = down || in->axis_pressed[btn];
    }
    gb_set_button(gb, btn, down);
}

void input_init(InputState *in) {
    memset(in, 0, sizeof(*in));
    in->controller_id = -1;
    input_open_first_controller(in);
}

void input_shutdown(InputState *in) {
    if (in->controller) {
        SDL_GameControllerClose(in->controller);
        in->controller = NULL;
        in->controller_id = -1;
    }
}

void input_open_first_controller(InputState *in) {
    if (in->controller) {
        return;
    }
    int count = SDL_NumJoysticks();
    for (int i = 0; i < count; ++i) {
        if (SDL_IsGameController(i)) {
            in->controller = SDL_GameControllerOpen(i);
            if (in->controller) {
                SDL_Joystick *js = SDL_GameControllerGetJoystick(in->controller);
                in->controller_id = SDL_JoystickInstanceID(js);
                break;
            }
        }
    }
}

void input_clear(InputState *in, Gb *gb) {
    memset(in->key_pressed, 0, sizeof(in->key_pressed));
    memset(in->pad_pressed, 0, sizeof(in->pad_pressed));
    memset(in->axis_pressed, 0, sizeof(in->axis_pressed));
    for (int i = 0; i < GB_BTN_COUNT; ++i) {
        gb_set_button(gb, (GbButton)i, false);
    }
}

void input_handle_event(InputState *in, const AppConfig *cfg, Gb *gb, const SDL_Event *ev) {
    switch (ev->type) {
    case SDL_CONTROLLERDEVICEADDED:
        if (!in->controller && SDL_IsGameController(ev->cdevice.which)) {
            in->controller = SDL_GameControllerOpen(ev->cdevice.which);
            if (in->controller) {
                SDL_Joystick *js = SDL_GameControllerGetJoystick(in->controller);
                in->controller_id = SDL_JoystickInstanceID(js);
            }
        }
        break;

    case SDL_CONTROLLERDEVICEREMOVED:
        if (in->controller && ev->cdevice.which == in->controller_id) {
            SDL_GameControllerClose(in->controller);
            in->controller = NULL;
            in->controller_id = -1;
            memset(in->pad_pressed, 0, sizeof(in->pad_pressed));
            memset(in->axis_pressed, 0, sizeof(in->axis_pressed));
            for (int i = 0; i < GB_BTN_COUNT; ++i) {
                sync_button(in, gb, (GbButton)i);
            }
            input_open_first_controller(in);
        }
        break;

    case SDL_KEYDOWN:
    case SDL_KEYUP: {
        if (ev->key.repeat) {
            break;
        }
        bool down = (ev->type == SDL_KEYDOWN);
        /* Ignore gameplay keys while Ctrl/Alt shortcut modifiers are held */
        if (down && (ev->key.keysym.mod & (KMOD_CTRL | KMOD_ALT))) {
            break;
        }
        for (int i = 0; i < GB_BTN_COUNT; ++i) {
            if (ev->key.keysym.scancode == cfg->key_map[i]) {
                in->key_pressed[i] = down;
                sync_button(in, gb, (GbButton)i);
            }
        }
        break;
    }

    case SDL_CONTROLLERBUTTONDOWN:
    case SDL_CONTROLLERBUTTONUP: {
        bool down = (ev->type == SDL_CONTROLLERBUTTONDOWN);
        for (int i = 0; i < GB_BTN_COUNT; ++i) {
            if ((SDL_GameControllerButton)ev->cbutton.button == cfg->pad_map[i]) {
                in->pad_pressed[i] = down;
                sync_button(in, gb, (GbButton)i);
            }
        }
        break;
    }

    case SDL_CONTROLLERAXISMOTION: {
        const Sint16 deadzone = 12000;
        if (ev->caxis.axis == SDL_CONTROLLER_AXIS_LEFTX) {
            in->axis_pressed[GB_BTN_LEFT] = (ev->caxis.value < -deadzone);
            in->axis_pressed[GB_BTN_RIGHT] = (ev->caxis.value > deadzone);
            sync_button(in, gb, GB_BTN_LEFT);
            sync_button(in, gb, GB_BTN_RIGHT);
        } else if (ev->caxis.axis == SDL_CONTROLLER_AXIS_LEFTY) {
            in->axis_pressed[GB_BTN_UP] = (ev->caxis.value < -deadzone);
            in->axis_pressed[GB_BTN_DOWN] = (ev->caxis.value > deadzone);
            sync_button(in, gb, GB_BTN_UP);
            sync_button(in, gb, GB_BTN_DOWN);
        }
        break;
    }

    default:
        break;
    }
}

const char *input_button_label(GbButton btn) {
    static const char *LABELS[GB_BTN_COUNT] = {
        "D-Pad Right", "D-Pad Left", "D-Pad Up", "D-Pad Down",
        "A Button", "B Button", "Select", "Start"
    };
    return (unsigned)btn < GB_BTN_COUNT ? LABELS[btn] : "?";
}

const char *input_key_name(SDL_Scancode sc) {
    const char *name = SDL_GetScancodeName(sc);
    return (name && name[0] != '\0') ? name : "Unbound";
}

const char *input_pad_name(SDL_GameControllerButton bt) {
    const char *name = SDL_GameControllerGetStringForButton(bt);
    return (name && name[0] != '\0') ? name : "Unbound";
}
