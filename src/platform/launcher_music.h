#ifndef DMGCORE_LAUNCHER_MUSIC_H
#define DMGCORE_LAUNCHER_MUSIC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum LauncherSfx {
    LAUNCHER_SFX_MOVE = 0,
    LAUNCHER_SFX_LAUNCH = 1,
    LAUNCHER_SFX_REMOVE = 2,
    LAUNCHER_SFX_TOGGLE = 3
} LauncherSfx;

typedef struct LauncherMusic {
    int sample_rate;
    bool enabled;
    uint8_t channel_mute_mask; /* bit 0..3 = CH1..CH4 muted */

    /* Song sequencer state */
    double sample_pos;
    double step_samples;
    uint32_t step;             /* Current 16th-note step (0..127) */
    uint32_t intro_samples;    /* Samples elapsed in startup chime */
    bool intro_active;

    /* CH1 (lead pulse) */
    double ch1_phase;
    double ch1_freq;
    float ch1_env;
    bool ch1_on;

    /* CH2 (harmony / arp pulse) */
    double ch2_phase;
    double ch2_freq;
    float ch2_env;
    bool ch2_on;

    /* CH3 (triangle wave bass) */
    double ch3_phase;
    double ch3_freq;
    float ch3_env;
    bool ch3_on;

    /* CH4 (LFSR noise drums) */
    uint16_t lfsr;
    uint32_t noise_div;
    uint32_t noise_timer;
    float ch4_env;
    uint8_t ch4_type; /* 0=off, 1=hat, 2=snare, 3=kick */
    double kick_phase;
    double kick_freq;

    /* UI SFX overlay */
    bool sfx_active;
    LauncherSfx sfx_kind;
    uint32_t sfx_samples;
    double sfx_phase;

    /* DC blocker */
    float hp_cap_l;
    float hp_cap_r;

    /* Live equalizer levels (0..1) for CH1..CH4 */
    float eq[4];
} LauncherMusic;

void launcher_music_init(LauncherMusic *m, int sample_rate, bool enabled);
void launcher_music_restart_intro(LauncherMusic *m);
void launcher_music_set_enabled(LauncherMusic *m, bool enabled);
void launcher_music_set_channel_mute_mask(LauncherMusic *m, uint8_t mask);
void launcher_music_play_sfx(LauncherMusic *m, LauncherSfx sfx);
void launcher_music_generate(LauncherMusic *m, float *out_lr, size_t frame_count);

#endif /* DMGCORE_LAUNCHER_MUSIC_H */
