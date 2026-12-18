#include "launcher_music.h"

#include <math.h>
#include <string.h>

#define NOTE_REST 0
#define NOTE_TIE  255

/* MIDI note numbers (C4 = 60, A4 = 69) */
enum {
    C2 = 36, D2 = 38, E2 = 40, F2 = 41, G2 = 43, A2 = 45, B2 = 47,
    C3 = 48, D3 = 50, E3 = 52, F3 = 53, G3 = 55, A3 = 57, B3 = 59,
    C4 = 60, D4 = 62, E4 = 64, F4 = 65, G4 = 67, A4 = 69, B4 = 71,
    C5 = 72, D5 = 74, E5 = 76, F5 = 77, G5 = 79, A5 = 81, B5 = 83,
    C6 = 84
};

/* Original 8-bar upbeat DMG chiptune loop (128 BPM, 16th notes = 128 steps)
 * Progression: Cmaj | Gmaj | Amin | Fmaj | Cmaj | Gmaj | Fmaj | Gmaj */
static const uint8_t CH1_LEAD[128] = {
    /* Bar 0: C */
    E5, NOTE_TIE, G5, E5,  C5, NOTE_TIE, NOTE_REST, D5,
    E5, NOTE_TIE, G5, A5,  G5, NOTE_TIE, NOTE_REST, NOTE_REST,
    /* Bar 1: G */
    D5, NOTE_TIE, G5, D5,  B4, NOTE_TIE, NOTE_REST, C5,
    D5, E5, F5, E5,        D5, NOTE_TIE, NOTE_REST, NOTE_REST,
    /* Bar 2: Am */
    C5, NOTE_TIE, E5, C5,  A4, NOTE_TIE, NOTE_REST, B4,
    C5, D5, E5, G5,        E5, NOTE_TIE, NOTE_REST, NOTE_REST,
    /* Bar 3: F -> G feel */
    F5, NOTE_TIE, E5, C5,  A4, NOTE_TIE, C5, D5,
    E5, NOTE_TIE, D5, NOTE_TIE, NOTE_REST, NOTE_REST, G4, A4,
    /* Bar 4: C (soaring variation) */
    G5, NOTE_TIE, E5, G5,  C6, NOTE_TIE, B5, A5,
    G5, NOTE_TIE, E5, D5,  C5, NOTE_TIE, NOTE_REST, E5,
    /* Bar 5: G */
    D5, NOTE_TIE, B4, D5,  G5, NOTE_TIE, F5, E5,
    D5, NOTE_TIE, B4, C5,  D5, NOTE_TIE, NOTE_REST, D5,
    /* Bar 6: F */
    F5, NOTE_TIE, A5, G5,  F5, E5, C5, A4,
    C5, NOTE_TIE, F5, E5,  D5, NOTE_TIE, NOTE_REST, NOTE_REST,
    /* Bar 7: G turnaround */
    G5, NOTE_TIE, F5, E5,  D5, E5, F5, G5,
    B5, NOTE_TIE, A5, G5,  D5, NOTE_TIE, G4, NOTE_REST
};

/* Sparkling retro arpeggio accompaniment (12.5% / 25% pulse) */
static const uint8_t CH2_ARP[128] = {
    /* Bar 0: C */
    C4, E4, G4, C5,  E4, G4, C5, G4,  C4, E4, G4, C5,  E4, G4, C5, G4,
    /* Bar 1: G */
    B3, D4, G4, B4,  D4, G4, B4, G4,  B3, D4, G4, B4,  D4, G4, B4, G4,
    /* Bar 2: Am */
    A3, C4, E4, A4,  C4, E4, A4, E4,  A3, C4, E4, A4,  C4, E4, A4, E4,
    /* Bar 3: F */
    F3, A3, C4, F4,  A3, C4, F4, C4,  G3, B3, D4, G4,  B3, D4, G4, D4,
    /* Bar 4: C */
    C4, E4, G4, C5,  G4, E4, C5, E4,  C4, E4, G4, C5,  G4, E4, C5, E4,
    /* Bar 5: G */
    G3, B3, D4, G4,  D4, B3, G4, B3,  G3, B3, D4, G4,  D4, B3, G4, B3,
    /* Bar 6: F */
    F3, A3, C4, F4,  C4, A3, F4, A3,  F3, A3, C4, F4,  C4, A3, F4, A3,
    /* Bar 7: G */
    G3, B3, D4, G4,  B3, D4, G4, D4,  G3, B3, D4, G4,  D4, B3, G3, NOTE_REST
};

/* Classic 4-bit quantized triangle wave bassline */
static const uint8_t CH3_BASS[128] = {
    /* Bar 0: C */
    C3, NOTE_REST, C3, NOTE_REST,  G2, NOTE_REST, C3, G2,
    C3, NOTE_REST, C3, D3,         E3, NOTE_REST, G2, NOTE_REST,
    /* Bar 1: G */
    G2, NOTE_REST, G2, NOTE_REST,  D3, NOTE_REST, G2, D3,
    G2, NOTE_REST, G2, A2,         B2, NOTE_REST, D3, NOTE_REST,
    /* Bar 2: Am */
    A2, NOTE_REST, A2, NOTE_REST,  E2, NOTE_REST, A2, E2,
    A2, NOTE_REST, A2, B2,         C3, NOTE_REST, E2, NOTE_REST,
    /* Bar 3: F -> G */
    F2, NOTE_REST, F2, NOTE_REST,  C3, NOTE_REST, F2, C3,
    G2, NOTE_REST, G2, NOTE_REST,  D3, NOTE_REST, G2, B2,
    /* Bar 4: C */
    C3, NOTE_REST, G2, NOTE_REST,  C3, NOTE_REST, E3, C3,
    C3, NOTE_REST, G2, NOTE_REST,  C3, G2, E2, G2,
    /* Bar 5: G */
    G2, NOTE_REST, D3, NOTE_REST,  G2, NOTE_REST, B2, G2,
    G2, NOTE_REST, D3, NOTE_REST,  G2, D2, G2, B2,
    /* Bar 6: F */
    F2, NOTE_REST, C3, NOTE_REST,  F2, NOTE_REST, A2, F2,
    F2, NOTE_REST, C3, NOTE_REST,  F2, C3, E3, F3,
    /* Bar 7: G */
    G2, NOTE_REST, D3, NOTE_REST,  G2, NOTE_REST, B2, D3,
    G2, NOTE_REST, D3, NOTE_REST,  G2, NOTE_REST, G2, NOTE_REST
};

/* Drum pattern: 0=off, 1=hi-hat, 2=snare, 3=kick */
static const uint8_t CH4_DRUMS[16] = {
    3, 0, 1, 0,  2, 0, 1, 1,  3, 0, 3, 1,  2, 0, 1, 1
};

/* Classic 4-bit DMG triangle wave lookup (32 samples) */
static const uint8_t WAVE_TRI[32] = {
    15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0,
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15
};

static double midi_to_hz(uint8_t note) {
    return 440.0 * pow(2.0, ((double)note - 69.0) / 12.0);
}

static float pulse_sample(double phase, float duty) {
    double p = phase - floor(phase);
    return (p < (double)duty) ? 1.0f : -1.0f;
}

static void trigger_step(LauncherMusic *m) {
    uint32_t s = m->step & 127u;

    /* CH1 */
    uint8_t n1 = CH1_LEAD[s];
    if (n1 == NOTE_REST) {
        m->ch1_on = false;
    } else if (n1 != NOTE_TIE) {
        m->ch1_freq = midi_to_hz(n1);
        m->ch1_env = 0.85f;
        m->ch1_on = true;
    }

    /* CH2 */
    uint8_t n2 = CH2_ARP[s];
    if (n2 == NOTE_REST) {
        m->ch2_on = false;
    } else {
        m->ch2_freq = midi_to_hz(n2);
        m->ch2_env = 0.42f;
        m->ch2_on = true;
    }

    /* CH3 */
    uint8_t n3 = CH3_BASS[s];
    if (n3 == NOTE_REST) {
        m->ch3_on = false;
    } else {
        m->ch3_freq = midi_to_hz(n3);
        m->ch3_env = 0.72f;
        m->ch3_on = true;
    }

    /* CH4 */
    uint8_t d = CH4_DRUMS[s & 15u];
    if (d != 0u) {
        m->ch4_type = d;
        if (d == 1u) {
            m->ch4_env = 0.22f;
            m->noise_div = 4u;
        } else if (d == 2u) {
            m->ch4_env = 0.58f;
            m->noise_div = 14u;
        } else {
            m->ch4_env = 0.75f;
            m->kick_phase = 0.0;
            m->kick_freq = 160.0;
        }
        m->noise_timer = 0u;
    }

    m->step = (s + 1u) & 127u;
}

void launcher_music_init(LauncherMusic *m, int sample_rate, bool enabled) {
    memset(m, 0, sizeof(*m));
    m->sample_rate = sample_rate > 0 ? sample_rate : 48000;
    m->enabled = enabled;
    /* 128 BPM, 16th-note step duration = 60 / (128 * 4) = 0.1171875 s */
    m->step_samples = (double)m->sample_rate * (60.0 / (128.0 * 4.0));
    m->lfsr = 0x7FFFu;
    m->intro_active = true;
    m->intro_samples = 0u;
}

void launcher_music_restart_intro(LauncherMusic *m) {
    m->step = 0u;
    m->sample_pos = 0.0;
    m->intro_active = true;
    m->intro_samples = 0u;
    m->ch1_on = m->ch2_on = m->ch3_on = false;
    m->ch1_env = m->ch2_env = m->ch3_env = m->ch4_env = 0.0f;
}

void launcher_music_set_enabled(LauncherMusic *m, bool enabled) {
    m->enabled = enabled;
    if (!enabled) {
        m->ch1_on = m->ch2_on = m->ch3_on = false;
        m->ch1_env = m->ch2_env = m->ch3_env = m->ch4_env = 0.0f;
        memset(m->eq, 0, sizeof(m->eq));
    }
}

void launcher_music_set_channel_mute_mask(LauncherMusic *m, uint8_t mask) {
    m->channel_mute_mask = mask & 0x0Fu;
}

void launcher_music_play_sfx(LauncherMusic *m, LauncherSfx sfx) {
    m->sfx_active = true;
    m->sfx_kind = sfx;
    m->sfx_samples = 0u;
    m->sfx_phase = 0.0;
}

static float generate_sfx_sample(LauncherMusic *m) {
    if (!m->sfx_active) {
        return 0.0f;
    }
    double t = (double)m->sfx_samples / (double)m->sample_rate;
    double freq = 880.0;
    float env = 0.0f;
    double dur = 0.08;

    switch (m->sfx_kind) {
    case LAUNCHER_SFX_MOVE:
        dur = 0.055;
        freq = (t < 0.025) ? 660.0 : 880.0;
        env = 0.25f * (float)(1.0 - t / dur);
        break;
    case LAUNCHER_SFX_LAUNCH:
        dur = 0.26;
        if (t < 0.06) freq = 523.25;
        else if (t < 0.12) freq = 659.25;
        else if (t < 0.18) freq = 783.99;
        else freq = 1046.50;
        env = 0.34f * (float)(1.0 - t / dur);
        break;
    case LAUNCHER_SFX_REMOVE:
        dur = 0.12;
        freq = 330.0 - 150.0 * (t / dur);
        env = 0.28f * (float)(1.0 - t / dur);
        break;
    case LAUNCHER_SFX_TOGGLE:
        dur = 0.07;
        freq = 740.0 + 220.0 * (t / dur);
        env = 0.24f * (float)(1.0 - t / dur);
        break;
    }

    if (t >= dur) {
        m->sfx_active = false;
        return 0.0f;
    }

    m->sfx_phase += freq / (double)m->sample_rate;
    m->sfx_samples++;
    return pulse_sample(m->sfx_phase, 0.25f) * env;
}

void launcher_music_generate(LauncherMusic *m, float *out_lr, size_t frame_count) {
    double sr = (double)m->sample_rate;
    uint32_t intro_len = (uint32_t)(sr * 0.95);

    for (size_t i = 0; i < frame_count; ++i) {
        float c1 = 0.0f, c2 = 0.0f, c3 = 0.0f, c4 = 0.0f;

        if (m->enabled) {
            if (m->intro_active) {
                /* Classic handheld-inspired sparkling boot chime (original arpeggio) */
                double t = (double)m->intro_samples / sr;
                if (t < 0.14) {
                    m->ch1_freq = midi_to_hz(C5);
                    m->ch1_env = 0.65f * (float)(1.0 - t / 0.18);
                } else if (t < 0.28) {
                    m->ch1_freq = midi_to_hz(G5);
                    m->ch1_env = 0.65f * (float)(1.0 - (t - 0.14) / 0.18);
                } else if (t < 0.90) {
                    m->ch1_freq = midi_to_hz(C6);
                    m->ch2_freq = midi_to_hz(E5);
                    float tail = (float)(1.0 - (t - 0.28) / 0.62);
                    m->ch1_env = 0.55f * tail;
                    m->ch2_env = 0.40f * tail;
                } else {
                    m->ch1_env = 0.0f;
                    m->ch2_env = 0.0f;
                }
                m->ch1_phase += m->ch1_freq / sr;
                m->ch2_phase += m->ch2_freq / sr;
                if (!(m->channel_mute_mask & 1u)) c1 = pulse_sample(m->ch1_phase, 0.50f) * m->ch1_env;
                if (!(m->channel_mute_mask & 2u)) c2 = pulse_sample(m->ch2_phase, 0.25f) * m->ch2_env;
                m->intro_samples++;
                if (m->intro_samples >= intro_len) {
                    m->intro_active = false;
                    m->sample_pos = 0.0;
                    trigger_step(m);
                }
            } else {
                m->sample_pos += 1.0;
                if (m->sample_pos >= m->step_samples) {
                    m->sample_pos -= m->step_samples;
                    trigger_step(m);
                }

                /* CH1 lead pulse with subtle retro vibrato */
                if (m->ch1_on && m->ch1_env > 0.001f) {
                    double vib = 1.0 + 0.004 * sin(2.0 * 3.14159265 * 6.0 * (m->sample_pos / sr + (double)m->step * 0.117));
                    m->ch1_phase += (m->ch1_freq * vib) / sr;
                    if (!(m->channel_mute_mask & 1u)) {
                        c1 = pulse_sample(m->ch1_phase, 0.50f) * m->ch1_env;
                    }
                    m->ch1_env *= 0.99972f;
                }

                /* CH2 crisp 12.5% pulse arpeggio */
                if (m->ch2_on && m->ch2_env > 0.001f) {
                    m->ch2_phase += m->ch2_freq / sr;
                    if (!(m->channel_mute_mask & 2u)) {
                        c2 = pulse_sample(m->ch2_phase, 0.125f) * m->ch2_env;
                    }
                    m->ch2_env *= 0.99935f;
                }

                /* CH3 quantized triangle wave bass */
                if (m->ch3_on && m->ch3_env > 0.001f) {
                    m->ch3_phase += m->ch3_freq / sr;
                    double p = m->ch3_phase - floor(m->ch3_phase);
                    uint8_t idx = (uint8_t)(p * 32.0) & 31u;
                    float tri = ((float)WAVE_TRI[idx] / 7.5f) - 1.0f;
                    if (!(m->channel_mute_mask & 4u)) {
                        c3 = tri * m->ch3_env;
                    }
                    m->ch3_env *= 0.99968f;
                }

                /* CH4 drums (kick pitch-drop + LFSR snare/hat) */
                if (m->ch4_type != 0u && m->ch4_env > 0.001f) {
                    if (m->ch4_type == 3u) {
                        /* Punchy retro kick */
                        m->kick_phase += m->kick_freq / sr;
                        m->kick_freq *= 0.9985;
                        if (m->kick_freq < 48.0) m->kick_freq = 48.0;
                        float k = (m->kick_phase - floor(m->kick_phase) < 0.5) ? 1.0f : -1.0f;
                        if (!(m->channel_mute_mask & 8u)) {
                            c4 = k * m->ch4_env * 0.7f;
                        }
                        m->ch4_env *= 0.9986f;
                    } else {
                        m->noise_timer++;
                        if (m->noise_timer >= m->noise_div) {
                            m->noise_timer = 0u;
                            uint16_t bit = (uint16_t)((m->lfsr & 1u) ^ ((m->lfsr >> 1) & 1u));
                            m->lfsr = (uint16_t)((m->lfsr >> 1) | (bit << 14));
                        }
                        float n = (m->lfsr & 1u) ? 1.0f : -1.0f;
                        if (!(m->channel_mute_mask & 8u)) {
                            c4 = n * m->ch4_env;
                        }
                        m->ch4_env *= (m->ch4_type == 1u) ? 0.9965f : 0.9989f;
                    }
                }
            }
        }

        float sfx = generate_sfx_sample(m);

        /* Subtle stereo width mirroring DMG panning */
        float raw_l = (c1 * 0.24f + c2 * 0.30f + c3 * 0.28f + c4 * 0.20f + sfx * 0.40f) * 0.42f;
        float raw_r = (c1 * 0.28f + c2 * 0.18f + c3 * 0.28f + c4 * 0.22f + sfx * 0.40f) * 0.42f;

        /* Analog DC-blocking high-pass filter */
        float out_l = raw_l - m->hp_cap_l;
        m->hp_cap_l = raw_l - out_l * 0.996f;
        float out_r = raw_r - m->hp_cap_r;
        m->hp_cap_r = raw_r - out_r * 0.996f;

        if (out_l > 0.95f) out_l = 0.95f;
        if (out_l < -0.95f) out_l = -0.95f;
        if (out_r > 0.95f) out_r = 0.95f;
        if (out_r < -0.95f) out_r = -0.95f;

        out_lr[i * 2u] = out_l;
        out_lr[i * 2u + 1u] = out_r;

        /* Track live VU/equalizer levels for the UI bars */
        float l1 = fabsf(c1), l2 = fabsf(c2), l3 = fabsf(c3), l4 = fabsf(c4);
        m->eq[0] = (l1 > m->eq[0]) ? l1 : m->eq[0] * 0.9993f;
        m->eq[1] = (l2 > m->eq[1]) ? l2 : m->eq[1] * 0.9993f;
        m->eq[2] = (l3 > m->eq[2]) ? l3 : m->eq[2] * 0.9993f;
        m->eq[3] = (l4 > m->eq[3]) ? l4 : m->eq[3] * 0.9993f;
    }
}
