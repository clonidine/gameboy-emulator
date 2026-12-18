#ifndef DMGCORE_INPUT_H
#define DMGCORE_INPUT_H

#include "config.h"
#include "gb.h"

#include <SDL.h>

typedef struct InputState {
    SDL_GameController *controller;
    SDL_JoystickID controller_id;
    bool key_pressed[GB_BTN_COUNT];
    bool pad_pressed[GB_BTN_COUNT];
    bool axis_pressed[4]; /* right, left, up, down */
} InputState;

void input_init(InputState *in);
void input_shutdown(InputState *in);
void input_open_first_controller(InputState *in);
void input_handle_event(InputState *in, const AppConfig *cfg, Gb *gb, const SDL_Event *ev);
void input_clear(InputState *in, Gb *gb);

const char *input_button_label(GbButton btn);
const char *input_key_name(SDL_Scancode sc);
const char *input_pad_name(SDL_GameControllerButton bt);

#endif /* DMGCORE_INPUT_H */
