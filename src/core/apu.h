#ifndef DMGCORE_APU_H
#define DMGCORE_APU_H

#include "gb_types.h"

#define GB_AUDIO_BATCH_FRAMES 256

typedef struct GbApuCh1 {
    uint8_t nr10, nr11, nr12, nr13, nr14;
    bool enabled;
    bool dac_enabled;
    uint16_t timer;
    uint8_t duty_pos;
    uint16_t length_counter;
    uint8_t volume;
    uint8_t env_timer;
    bool env_active;
    /* Sweep */
    uint16_t sweep_shadow;
    uint8_t sweep_timer;
    bool sweep_enabled;
    bool sweep_neg_used;
} GbApuCh1;

typedef struct GbApuCh2 {
    uint8_t nr21, nr22, nr23, nr24;
    bool enabled;
    bool dac_enabled;
    uint16_t timer;
    uint8_t duty_pos;
    uint16_t length_counter;
    uint8_t volume;
    uint8_t env_timer;
    bool env_active;
} GbApuCh2;

typedef struct GbApuCh3 {
    uint8_t nr30, nr31, nr32, nr33, nr34;
    bool enabled;
    bool dac_enabled;
    uint16_t timer;
    uint8_t pos;            /* 0..31 sample nibble index */
    uint8_t sample_buffer;  /* Last read byte from wave RAM */
    uint16_t length_counter;
    uint8_t wave_ram[16];
    uint8_t last_access_ticks; /* Tracks recent wave read for DMG quirk */
} GbApuCh3;

typedef struct GbApuCh4 {
    uint8_t nr41, nr42, nr43, nr44;
    bool enabled;
    bool dac_enabled;
    uint32_t timer;
    uint16_t lfsr;
    uint16_t length_counter;
    uint8_t volume;
    uint8_t env_timer;
    bool env_active;
} GbApuCh4;

typedef struct GbApu {
    GbApuCh1 ch1;
    GbApuCh2 ch2;
    GbApuCh3 ch3;
    GbApuCh4 ch4;

    uint8_t nr50; /* Master volume / Vin */
    uint8_t nr51; /* Channel panning */
    uint8_t nr52; /* Power & status */
    bool powered;

    uint8_t frame_seq_step; /* 0..7 */

    /* Downsampling & high-pass filter */
    double sample_accum_l;
    double sample_accum_r;
    uint32_t sample_accum_count;
    uint32_t sample_phase; /* Fixed-point phase mod GB_CLOCK_HZ */
    float hp_cap_l;
    float hp_cap_r;

    /* Per-channel user mute mask (bit 0..3 = CH1..CH4 muted if set) */
    uint8_t user_mute_mask;

    /* Batch output buffer */
    float batch[GB_AUDIO_BATCH_FRAMES * 2];
    size_t batch_frames;
    GbAudioCallback callback;
    void *userdata;
} GbApu;

void gb_apu_init(GbApu *a, bool skip_boot_rom);
void gb_apu_tick_mcycle(Gb *gb);
void gb_apu_clock_frame_sequencer(Gb *gb);
uint8_t gb_apu_read(const GbApu *a, uint16_t addr);
void gb_apu_write(Gb *gb, uint16_t addr, uint8_t value);

#endif /* DMGCORE_APU_H */
