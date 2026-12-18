#include "gb.h"

#include <string.h>

static const uint8_t DUTY_TABLE[4][8] = {
    {0, 0, 0, 0, 0, 0, 0, 1}, /* 12.5% */
    {1, 0, 0, 0, 0, 0, 0, 1}, /* 25%   */
    {1, 0, 0, 0, 0, 1, 1, 1}, /* 50%   */
    {0, 1, 1, 1, 1, 1, 1, 0}, /* 75%   */
};

static const uint8_t NOISE_DIVISORS[8] = {8, 16, 32, 48, 64, 80, 96, 112};

/* Returns true if the frame sequencer's NEXT step will NOT clock length (odd next step => even cur) */
static bool extra_length_clock_step(const GbApu *a) {
    return (a->frame_seq_step & 1u) != 0u;
}

static uint16_t ch1_period(const GbApuCh1 *c) {
    uint16_t freq = (uint16_t)(c->nr13 | (((uint16_t)c->nr14 & 0x07u) << 8));
    return (uint16_t)((2048u - freq) * 4u);
}

static uint16_t ch2_period(const GbApuCh2 *c) {
    uint16_t freq = (uint16_t)(c->nr23 | (((uint16_t)c->nr24 & 0x07u) << 8));
    return (uint16_t)((2048u - freq) * 4u);
}

static uint16_t ch3_period(const GbApuCh3 *c) {
    uint16_t freq = (uint16_t)(c->nr33 | (((uint16_t)c->nr34 & 0x07u) << 8));
    return (uint16_t)((2048u - freq) * 2u);
}

static uint32_t ch4_period(const GbApuCh4 *c) {
    uint32_t shift = (uint32_t)(c->nr43 >> 4);
    uint32_t div = NOISE_DIVISORS[c->nr43 & 0x07u];
    return div << shift;
}

static uint16_t ch1_calc_sweep(GbApuCh1 *c) {
    uint8_t shift = c->nr10 & 0x07u;
    uint16_t delta = (uint16_t)(c->sweep_shadow >> shift);
    uint16_t next;
    if (c->nr10 & 0x08u) {
        c->sweep_neg_used = true;
        next = (uint16_t)(c->sweep_shadow - delta);
    } else {
        next = (uint16_t)(c->sweep_shadow + delta);
    }
    if (next > 2047u) {
        c->enabled = false;
    }
    return next;
}

static void apu_clock_sweep(GbApu *a) {
    GbApuCh1 *c = &a->ch1;
    if (c->sweep_timer > 0u) {
        c->sweep_timer--;
    }
    if (c->sweep_timer == 0u) {
        uint8_t period = (c->nr10 >> 4) & 0x07u;
        c->sweep_timer = period ? period : 8u;
        if (c->sweep_enabled && period != 0u) {
            uint16_t next = ch1_calc_sweep(c);
            uint8_t shift = c->nr10 & 0x07u;
            if (next <= 2047u && shift != 0u) {
                c->sweep_shadow = next;
                c->nr13 = (uint8_t)(next & 0xFFu);
                c->nr14 = (uint8_t)((c->nr14 & 0xF8u) | ((next >> 8) & 0x07u));
                (void)ch1_calc_sweep(c); /* Second overflow check per DMG hardware */
            }
        }
    }
}

static void apu_clock_length(GbApu *a) {
    if ((a->ch1.nr14 & 0x40u) && a->ch1.length_counter > 0u) {
        if (--a->ch1.length_counter == 0u) {
            a->ch1.enabled = false;
        }
    }
    if ((a->ch2.nr24 & 0x40u) && a->ch2.length_counter > 0u) {
        if (--a->ch2.length_counter == 0u) {
            a->ch2.enabled = false;
        }
    }
    if ((a->ch3.nr34 & 0x40u) && a->ch3.length_counter > 0u) {
        if (--a->ch3.length_counter == 0u) {
            a->ch3.enabled = false;
        }
    }
    if ((a->ch4.nr44 & 0x40u) && a->ch4.length_counter > 0u) {
        if (--a->ch4.length_counter == 0u) {
            a->ch4.enabled = false;
        }
    }
}

static void env_step(uint8_t nr_x2, uint8_t *volume, uint8_t *timer, bool *active) {
    uint8_t period = nr_x2 & 0x07u;
    if (period == 0u || !(*active)) {
        return;
    }
    if (*timer > 0u) {
        (*timer)--;
    }
    if (*timer == 0u) {
        *timer = period;
        if (nr_x2 & 0x08u) {
            if (*volume < 15u) {
                (*volume)++;
            } else {
                *active = false;
            }
        } else {
            if (*volume > 0u) {
                (*volume)--;
            } else {
                *active = false;
            }
        }
    }
}

static void apu_clock_envelope(GbApu *a) {
    env_step(a->ch1.nr12, &a->ch1.volume, &a->ch1.env_timer, &a->ch1.env_active);
    env_step(a->ch2.nr22, &a->ch2.volume, &a->ch2.env_timer, &a->ch2.env_active);
    env_step(a->ch4.nr42, &a->ch4.volume, &a->ch4.env_timer, &a->ch4.env_active);
}

void gb_apu_clock_frame_sequencer(Gb *gb) {
    GbApu *a = &gb->apu;
    if (!a->powered) {
        return;
    }
    uint8_t step = a->frame_seq_step;
    if ((step & 1u) == 0u) {
        apu_clock_length(a);
    }
    if (step == 2u || step == 6u) {
        apu_clock_sweep(a);
    }
    if (step == 7u) {
        apu_clock_envelope(a);
    }
    a->frame_seq_step = (uint8_t)((step + 1u) & 7u);
}

static void apu_power_off(GbApu *a) {
    /* On DMG, powering off clears registers NR10..NR51, keeps wave RAM and length counters */
    uint16_t len1 = a->ch1.length_counter;
    uint16_t len2 = a->ch2.length_counter;
    uint16_t len3 = a->ch3.length_counter;
    uint16_t len4 = a->ch4.length_counter;
    uint8_t wave[16];
    memcpy(wave, a->ch3.wave_ram, sizeof(wave));

    memset(&a->ch1, 0, sizeof(a->ch1));
    memset(&a->ch2, 0, sizeof(a->ch2));
    memset(&a->ch3, 0, sizeof(a->ch3));
    memset(&a->ch4, 0, sizeof(a->ch4));

    a->ch1.length_counter = len1;
    a->ch2.length_counter = len2;
    a->ch3.length_counter = len3;
    a->ch4.length_counter = len4;
    memcpy(a->ch3.wave_ram, wave, sizeof(wave));

    a->nr50 = 0u;
    a->nr51 = 0u;
    a->powered = false;
    a->nr52 = 0u;
}

void gb_apu_init(GbApu *a, bool skip_boot_rom) {
    memset(a, 0, sizeof(*a));
    if (skip_boot_rom) {
        a->powered = true;
        a->nr52 = 0xF1u;
        a->nr51 = 0xF3u;
        a->nr50 = 0x77u;
        a->ch1.nr10 = 0x80u;
        a->ch1.nr11 = 0xBFu;
        a->ch1.nr12 = 0xF3u;
        a->ch1.nr13 = 0xFFu;
        a->ch1.nr14 = 0xBFu;
        a->ch1.dac_enabled = true;
        a->ch1.enabled = true;
        a->ch1.timer = ch1_period(&a->ch1);
        a->ch2.nr21 = 0x3Fu;
        a->ch2.nr23 = 0xFFu;
        a->ch2.nr24 = 0xBFu;
        a->ch3.nr30 = 0x7Fu;
        a->ch3.nr31 = 0xFFu;
        a->ch3.nr32 = 0x9Fu;
        a->ch3.nr33 = 0xFFu;
        a->ch3.nr34 = 0xBFu;
        a->ch4.nr41 = 0xFFu;
        a->ch4.nr44 = 0xBFu;
        a->ch4.lfsr = 0x7FFFu;
    }
}

static float channel_dac(uint8_t digital, bool dac_enabled) {
    if (!dac_enabled) {
        return 0.0f;
    }
    return ((float)digital / 7.5f) - 1.0f;
}

static void apu_mix_mcycle(GbApu *a) {
    float c1 = 0.0f, c2 = 0.0f, c3 = 0.0f, c4 = 0.0f;

    if (a->powered) {
        if (a->ch1.enabled && !(a->user_mute_mask & 0x01u)) {
            uint8_t duty = (a->ch1.nr11 >> 6) & 3u;
            uint8_t out = DUTY_TABLE[duty][a->ch1.duty_pos & 7u] ? a->ch1.volume : 0u;
            c1 = channel_dac(out, a->ch1.dac_enabled);
        }
        if (a->ch2.enabled && !(a->user_mute_mask & 0x02u)) {
            uint8_t duty = (a->ch2.nr21 >> 6) & 3u;
            uint8_t out = DUTY_TABLE[duty][a->ch2.duty_pos & 7u] ? a->ch2.volume : 0u;
            c2 = channel_dac(out, a->ch2.dac_enabled);
        }
        if (a->ch3.enabled && !(a->user_mute_mask & 0x04u)) {
            uint8_t sample = (a->ch3.pos & 1u) ? (uint8_t)(a->ch3.sample_buffer & 0x0Fu)
                                               : (uint8_t)(a->ch3.sample_buffer >> 4);
            uint8_t shift_code = (a->ch3.nr32 >> 5) & 3u;
            uint8_t out = (shift_code == 0u) ? 0u : (uint8_t)(sample >> (shift_code - 1u));
            c3 = channel_dac(out, a->ch3.dac_enabled);
        }
        if (a->ch4.enabled && !(a->user_mute_mask & 0x08u)) {
            uint8_t out = ((a->ch4.lfsr & 1u) == 0u) ? a->ch4.volume : 0u;
            c4 = channel_dac(out, a->ch4.dac_enabled);
        }
    }

    float left = 0.0f, right = 0.0f;
    if (a->nr51 & 0x10u) left += c1;
    if (a->nr51 & 0x20u) left += c2;
    if (a->nr51 & 0x40u) left += c3;
    if (a->nr51 & 0x80u) left += c4;
    if (a->nr51 & 0x01u) right += c1;
    if (a->nr51 & 0x02u) right += c2;
    if (a->nr51 & 0x04u) right += c3;
    if (a->nr51 & 0x08u) right += c4;

    float vol_l = (float)(((a->nr50 >> 4) & 7u) + 1u) / 8.0f;
    float vol_r = (float)((a->nr50 & 7u) + 1u) / 8.0f;
    left *= (vol_l * 0.25f);
    right *= (vol_r * 0.25f);

    a->sample_accum_l += (double)left;
    a->sample_accum_r += (double)right;
    a->sample_accum_count++;

    a->sample_phase += 4u * GB_AUDIO_RATE;
    if (a->sample_phase >= GB_CLOCK_HZ) {
        a->sample_phase -= GB_CLOCK_HZ;
        float avg_l = (float)(a->sample_accum_l / (double)a->sample_accum_count);
        float avg_r = (float)(a->sample_accum_r / (double)a->sample_accum_count);
        a->sample_accum_l = 0.0;
        a->sample_accum_r = 0.0;
        a->sample_accum_count = 0u;

        /* DMG analog DC-blocking high-pass filter (charge factor ~0.996 @ 48 kHz) */
        float out_l = avg_l - a->hp_cap_l;
        a->hp_cap_l = avg_l - out_l * 0.996f;
        float out_r = avg_r - a->hp_cap_r;
        a->hp_cap_r = avg_r - out_r * 0.996f;

        if (a->callback) {
            a->batch[a->batch_frames * 2u] = out_l;
            a->batch[a->batch_frames * 2u + 1u] = out_r;
            a->batch_frames++;
            if (a->batch_frames >= GB_AUDIO_BATCH_FRAMES) {
                a->callback(a->userdata, a->batch, a->batch_frames);
                a->batch_frames = 0u;
            }
        }
    }
}

void gb_apu_tick_mcycle(Gb *gb) {
    GbApu *a = &gb->apu;

    if (a->powered) {
        /* Step channels by 4 T-cycles */
        for (int t = 0; t < 4; ++t) {
            /* CH1 */
            if (a->ch1.enabled) {
                if (a->ch1.timer > 0u) {
                    a->ch1.timer--;
                }
                if (a->ch1.timer == 0u) {
                    a->ch1.timer = ch1_period(&a->ch1);
                    a->ch1.duty_pos = (uint8_t)((a->ch1.duty_pos + 1u) & 7u);
                }
            }
            /* CH2 */
            if (a->ch2.enabled) {
                if (a->ch2.timer > 0u) {
                    a->ch2.timer--;
                }
                if (a->ch2.timer == 0u) {
                    a->ch2.timer = ch2_period(&a->ch2);
                    a->ch2.duty_pos = (uint8_t)((a->ch2.duty_pos + 1u) & 7u);
                }
            }
            /* CH3 */
            if (a->ch3.last_access_ticks > 0u) {
                a->ch3.last_access_ticks--;
            }
            if (a->ch3.enabled) {
                if (a->ch3.timer > 0u) {
                    a->ch3.timer--;
                }
                if (a->ch3.timer == 0u) {
                    a->ch3.timer = ch3_period(&a->ch3);
                    a->ch3.pos = (uint8_t)((a->ch3.pos + 1u) & 31u);
                    a->ch3.sample_buffer = a->ch3.wave_ram[a->ch3.pos / 2u];
                    a->ch3.last_access_ticks = 2u;
                }
            }
            /* CH4 */
            if (a->ch4.enabled) {
                if (a->ch4.timer > 0u) {
                    a->ch4.timer--;
                }
                if (a->ch4.timer == 0u) {
                    uint32_t shift = (uint32_t)(a->ch4.nr43 >> 4);
                    a->ch4.timer = ch4_period(&a->ch4);
                    if (shift < 14u) {
                        uint16_t xor_bit = (uint16_t)((a->ch4.lfsr & 1u) ^
                                                      ((a->ch4.lfsr >> 1) & 1u));
                        a->ch4.lfsr = (uint16_t)((a->ch4.lfsr >> 1) | (xor_bit << 14));
                        if (a->ch4.nr43 & 0x08u) {
                            a->ch4.lfsr = (uint16_t)((a->ch4.lfsr & ~(1u << 6)) | (xor_bit << 6));
                        }
                    }
                }
            }
        }
    }

    apu_mix_mcycle(a);
}

uint8_t gb_apu_read(const GbApu *a, uint16_t addr) {
    if (addr >= 0xFF30u && addr <= 0xFF3Fu) {
        if (a->ch3.enabled) {
            if (a->ch3.last_access_ticks > 0u) {
                return a->ch3.wave_ram[a->ch3.pos / 2u];
            }
            return 0xFFu;
        }
        return a->ch3.wave_ram[addr - 0xFF30u];
    }

    switch (addr) {
    case 0xFF10u: return (uint8_t)(a->ch1.nr10 | 0x80u);
    case 0xFF11u: return (uint8_t)(a->ch1.nr11 | 0x3Fu);
    case 0xFF12u: return a->ch1.nr12;
    case 0xFF13u: return 0xFFu;
    case 0xFF14u: return (uint8_t)(a->ch1.nr14 | 0xBFu);

    case 0xFF15u: return 0xFFu;
    case 0xFF16u: return (uint8_t)(a->ch2.nr21 | 0x3Fu);
    case 0xFF17u: return a->ch2.nr22;
    case 0xFF18u: return 0xFFu;
    case 0xFF19u: return (uint8_t)(a->ch2.nr24 | 0xBFu);

    case 0xFF1Au: return (uint8_t)(a->ch3.nr30 | 0x7Fu);
    case 0xFF1Bu: return 0xFFu;
    case 0xFF1Cu: return (uint8_t)(a->ch3.nr32 | 0x9Fu);
    case 0xFF1Du: return 0xFFu;
    case 0xFF1Eu: return (uint8_t)(a->ch3.nr34 | 0xBFu);

    case 0xFF1Fu: return 0xFFu;
    case 0xFF20u: return 0xFFu;
    case 0xFF21u: return a->ch4.nr42;
    case 0xFF22u: return a->ch4.nr43;
    case 0xFF23u: return (uint8_t)(a->ch4.nr44 | 0xBFu);

    case 0xFF24u: return a->nr50;
    case 0xFF25u: return a->nr51;
    case 0xFF26u: {
        uint8_t status = a->powered ? 0x80u : 0x00u;
        if (a->ch1.enabled) status |= 0x01u;
        if (a->ch2.enabled) status |= 0x02u;
        if (a->ch3.enabled) status |= 0x04u;
        if (a->ch4.enabled) status |= 0x08u;
        return (uint8_t)(status | 0x70u);
    }
    default: return 0xFFu;
    }
}

void gb_apu_write(Gb *gb, uint16_t addr, uint8_t value) {
    GbApu *a = &gb->apu;

    /* Wave RAM is always writable (with DMG quirk if CH3 is active) */
    if (addr >= 0xFF30u && addr <= 0xFF3Fu) {
        if (a->ch3.enabled) {
            if (a->ch3.last_access_ticks > 0u) {
                a->ch3.wave_ram[a->ch3.pos / 2u] = value;
            }
        } else {
            a->ch3.wave_ram[addr - 0xFF30u] = value;
        }
        return;
    }

    if (addr == 0xFF26u) {
        bool turn_on = (value & 0x80u) != 0;
        if (a->powered && !turn_on) {
            apu_power_off(a);
        } else if (!a->powered && turn_on) {
            a->powered = true;
            a->frame_seq_step = 0u;
            a->nr52 = 0x80u;
        }
        return;
    }

    /* When powered off on DMG, only length counter writes (NRx1) are accepted */
    if (!a->powered) {
        switch (addr) {
        case 0xFF11u: a->ch1.length_counter = (uint16_t)(64u - (value & 0x3Fu)); break;
        case 0xFF16u: a->ch2.length_counter = (uint16_t)(64u - (value & 0x3Fu)); break;
        case 0xFF1Bu: a->ch3.length_counter = (uint16_t)(256u - value); break;
        case 0xFF20u: a->ch4.length_counter = (uint16_t)(64u - (value & 0x3Fu)); break;
        default: break;
        }
        return;
    }

    bool extra_len = extra_length_clock_step(a);

    switch (addr) {
    /* CH1 */
    case 0xFF10u: {
        bool old_neg = (a->ch1.nr10 & 0x08u) != 0;
        a->ch1.nr10 = value;
        if (old_neg && (value & 0x08u) == 0 && a->ch1.sweep_neg_used) {
            a->ch1.enabled = false;
        }
        break;
    }
    case 0xFF11u:
        a->ch1.nr11 = value;
        a->ch1.length_counter = (uint16_t)(64u - (value & 0x3Fu));
        break;
    case 0xFF12u:
        a->ch1.nr12 = value;
        a->ch1.dac_enabled = (value & 0xF8u) != 0;
        if (!a->ch1.dac_enabled) {
            a->ch1.enabled = false;
        }
        break;
    case 0xFF13u:
        a->ch1.nr13 = value;
        break;
    case 0xFF14u: {
        bool prev_len_en = (a->ch1.nr14 & 0x40u) != 0;
        bool new_len_en = (value & 0x40u) != 0;
        bool trigger = (value & 0x80u) != 0;
        a->ch1.nr14 = value;

        if (extra_len && !prev_len_en && new_len_en && a->ch1.length_counter > 0u) {
            if (--a->ch1.length_counter == 0u && !trigger) {
                a->ch1.enabled = false;
            }
        }
        if (trigger) {
            if (a->ch1.length_counter == 0u) {
                a->ch1.length_counter = (extra_len && new_len_en) ? 63u : 64u;
            }
            a->ch1.enabled = a->ch1.dac_enabled;
            a->ch1.timer = ch1_period(&a->ch1);
            a->ch1.volume = (a->ch1.nr12 >> 4) & 0x0Fu;
            a->ch1.env_timer = (a->ch1.nr12 & 0x07u) ? (a->ch1.nr12 & 0x07u) : 8u;
            a->ch1.env_active = true;
            /* Sweep init */
            uint8_t s_period = (a->ch1.nr10 >> 4) & 0x07u;
            uint8_t s_shift = a->ch1.nr10 & 0x07u;
            a->ch1.sweep_shadow = (uint16_t)(a->ch1.nr13 | (((uint16_t)a->ch1.nr14 & 0x07u) << 8));
            a->ch1.sweep_timer = s_period ? s_period : 8u;
            a->ch1.sweep_enabled = (s_period != 0u || s_shift != 0u);
            a->ch1.sweep_neg_used = false;
            if (s_shift != 0u) {
                (void)ch1_calc_sweep(&a->ch1);
            }
        }
        break;
    }

    /* CH2 */
    case 0xFF16u:
        a->ch2.nr21 = value;
        a->ch2.length_counter = (uint16_t)(64u - (value & 0x3Fu));
        break;
    case 0xFF17u:
        a->ch2.nr22 = value;
        a->ch2.dac_enabled = (value & 0xF8u) != 0;
        if (!a->ch2.dac_enabled) {
            a->ch2.enabled = false;
        }
        break;
    case 0xFF18u:
        a->ch2.nr23 = value;
        break;
    case 0xFF19u: {
        bool prev_len_en = (a->ch2.nr24 & 0x40u) != 0;
        bool new_len_en = (value & 0x40u) != 0;
        bool trigger = (value & 0x80u) != 0;
        a->ch2.nr24 = value;

        if (extra_len && !prev_len_en && new_len_en && a->ch2.length_counter > 0u) {
            if (--a->ch2.length_counter == 0u && !trigger) {
                a->ch2.enabled = false;
            }
        }
        if (trigger) {
            if (a->ch2.length_counter == 0u) {
                a->ch2.length_counter = (extra_len && new_len_en) ? 63u : 64u;
            }
            a->ch2.enabled = a->ch2.dac_enabled;
            a->ch2.timer = ch2_period(&a->ch2);
            a->ch2.volume = (a->ch2.nr22 >> 4) & 0x0Fu;
            a->ch2.env_timer = (a->ch2.nr22 & 0x07u) ? (a->ch2.nr22 & 0x07u) : 8u;
            a->ch2.env_active = true;
        }
        break;
    }

    /* CH3 */
    case 0xFF1Au:
        a->ch3.nr30 = value;
        a->ch3.dac_enabled = (value & 0x80u) != 0;
        if (!a->ch3.dac_enabled) {
            a->ch3.enabled = false;
        }
        break;
    case 0xFF1Bu:
        a->ch3.nr31 = value;
        a->ch3.length_counter = (uint16_t)(256u - value);
        break;
    case 0xFF1Cu:
        a->ch3.nr32 = value;
        break;
    case 0xFF1Du:
        a->ch3.nr33 = value;
        break;
    case 0xFF1Eu: {
        bool prev_len_en = (a->ch3.nr34 & 0x40u) != 0;
        bool new_len_en = (value & 0x40u) != 0;
        bool trigger = (value & 0x80u) != 0;
        a->ch3.nr34 = value;

        if (extra_len && !prev_len_en && new_len_en && a->ch3.length_counter > 0u) {
            if (--a->ch3.length_counter == 0u && !trigger) {
                a->ch3.enabled = false;
            }
        }
        if (trigger) {
            /* DMG wave RAM corruption quirk when re-triggering during active read */
            if (a->ch3.enabled && a->ch3.timer <= 2u) {
                uint8_t byte_pos = (uint8_t)(((a->ch3.pos + 1u) & 31u) / 2u);
                if (byte_pos < 4u) {
                    a->ch3.wave_ram[0] = a->ch3.wave_ram[byte_pos];
                } else {
                    uint8_t base = (uint8_t)(byte_pos & ~3u);
                    memcpy(a->ch3.wave_ram, &a->ch3.wave_ram[base], 4u);
                }
            }
            if (a->ch3.length_counter == 0u) {
                a->ch3.length_counter = (extra_len && new_len_en) ? 255u : 256u;
            }
            a->ch3.enabled = a->ch3.dac_enabled;
            a->ch3.pos = 0u;
            a->ch3.timer = (uint16_t)(ch3_period(&a->ch3) + 6u);
        }
        break;
    }

    /* CH4 */
    case 0xFF20u:
        a->ch4.nr41 = value;
        a->ch4.length_counter = (uint16_t)(64u - (value & 0x3Fu));
        break;
    case 0xFF21u:
        a->ch4.nr42 = value;
        a->ch4.dac_enabled = (value & 0xF8u) != 0;
        if (!a->ch4.dac_enabled) {
            a->ch4.enabled = false;
        }
        break;
    case 0xFF22u:
        a->ch4.nr43 = value;
        break;
    case 0xFF23u: {
        bool prev_len_en = (a->ch4.nr44 & 0x40u) != 0;
        bool new_len_en = (value & 0x40u) != 0;
        bool trigger = (value & 0x80u) != 0;
        a->ch4.nr44 = value;

        if (extra_len && !prev_len_en && new_len_en && a->ch4.length_counter > 0u) {
            if (--a->ch4.length_counter == 0u && !trigger) {
                a->ch4.enabled = false;
            }
        }
        if (trigger) {
            if (a->ch4.length_counter == 0u) {
                a->ch4.length_counter = (extra_len && new_len_en) ? 63u : 64u;
            }
            a->ch4.enabled = a->ch4.dac_enabled;
            a->ch4.timer = ch4_period(&a->ch4);
            a->ch4.lfsr = 0x7FFFu;
            a->ch4.volume = (a->ch4.nr42 >> 4) & 0x0Fu;
            a->ch4.env_timer = (a->ch4.nr42 & 0x07u) ? (a->ch4.nr42 & 0x07u) : 8u;
            a->ch4.env_active = true;
        }
        break;
    }

    case 0xFF24u: a->nr50 = value; break;
    case 0xFF25u: a->nr51 = value; break;
    default: break;
    }
}
