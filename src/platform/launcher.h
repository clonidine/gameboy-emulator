#ifndef DMGCORE_LAUNCHER_H
#define DMGCORE_LAUNCHER_H

#include "launcher_covers.h"
#include "launcher_music.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LAUNCHER_W 320
#define LAUNCHER_H 288

typedef enum LauncherAction {
    LAUNCHER_ACT_NONE = 0,
    LAUNCHER_ACT_SELECT_ROW,
    LAUNCHER_ACT_LAUNCH_SELECTED,
    LAUNCHER_ACT_OPEN_ROM,
    LAUNCHER_ACT_TOGGLE_MUSIC,
    LAUNCHER_ACT_CYCLE_PALETTE
} LauncherAction;

typedef struct LauncherState {
    int selected;   /* 0..count-1 = recent ROM, count = "+ OPEN ROM" button */
    int hover_row;  /* -1 = none, 0..count = row/open */
    bool hover_play;
    bool hover_music;
    uint32_t tick;
    uint32_t fb[LAUNCHER_W * LAUNCHER_H];
} LauncherState;

void launcher_init(LauncherState *ls);
void launcher_clamp_selection(LauncherState *ls, size_t recent_count);
void launcher_move(LauncherState *ls, int delta, size_t recent_count);

/* Map a launcher-space pixel coordinate (0..LAUNCHER_W-1, 0..LAUNCHER_H-1) */
LauncherAction launcher_hit_test(const LauncherState *ls, size_t recent_count, int lx, int ly,
                                 int *out_row);

void launcher_render(LauncherState *ls, const CoverCache *covers, const LauncherMusic *music,
                     const uint32_t palette[4], const char *palette_name, bool music_enabled,
                     bool muted, bool has_gamepad);

#endif /* DMGCORE_LAUNCHER_H */
