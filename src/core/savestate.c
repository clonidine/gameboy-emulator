#include "crc32.h"
#include "gb.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct StateWriter {
    uint8_t *buf;
    size_t len;
    size_t cap;
    bool oom;
} StateWriter;

static void sw_reserve(StateWriter *w, size_t extra) {
    if (w->oom) {
        return;
    }
    if (w->len + extra <= w->cap) {
        return;
    }
    size_t new_cap = w->cap ? w->cap * 2u : 65536u;
    while (new_cap < w->len + extra) {
        new_cap *= 2u;
    }
    uint8_t *next = (uint8_t *)realloc(w->buf, new_cap);
    if (!next) {
        w->oom = true;
        return;
    }
    w->buf = next;
    w->cap = new_cap;
}

static void sw_bytes(StateWriter *w, const void *src, size_t n) {
    sw_reserve(w, n);
    if (w->oom || n == 0u) {
        return;
    }
    memcpy(w->buf + w->len, src, n);
    w->len += n;
}

static void sw_u8(StateWriter *w, uint8_t v) { sw_bytes(w, &v, 1u); }
static void sw_bool(StateWriter *w, bool v) { sw_u8(w, v ? 1u : 0u); }

static void sw_u16(StateWriter *w, uint16_t v) {
    uint8_t b[2] = {(uint8_t)(v & 0xFFu), (uint8_t)(v >> 8)};
    sw_bytes(w, b, 2u);
}

static void sw_u32(StateWriter *w, uint32_t v) {
    uint8_t b[4] = {
        (uint8_t)(v & 0xFFu),
        (uint8_t)((v >> 8) & 0xFFu),
        (uint8_t)((v >> 16) & 0xFFu),
        (uint8_t)((v >> 24) & 0xFFu),
    };
    sw_bytes(w, b, 4u);
}

static void sw_u64(StateWriter *w, uint64_t v) {
    sw_u32(w, (uint32_t)(v & 0xFFFFFFFFu));
    sw_u32(w, (uint32_t)(v >> 32));
}

static void sw_f32(StateWriter *w, float v) {
    uint32_t bits;
    memcpy(&bits, &v, 4u);
    sw_u32(w, bits);
}

static void sw_f64(StateWriter *w, double v) {
    uint64_t bits;
    memcpy(&bits, &v, 8u);
    sw_u64(w, bits);
}

typedef struct StateReader {
    const uint8_t *buf;
    size_t len;
    size_t pos;
    bool err;
} StateReader;

static void sr_bytes(StateReader *r, void *dst, size_t n) {
    if (r->err || n > r->len - r->pos) {
        r->err = true;
        return;
    }
    if (n > 0u) {
        memcpy(dst, r->buf + r->pos, n);
        r->pos += n;
    }
}

static uint8_t sr_u8(StateReader *r) {
    uint8_t v = 0u;
    sr_bytes(r, &v, 1u);
    return v;
}

static bool sr_bool(StateReader *r) { return sr_u8(r) != 0u; }

static uint16_t sr_u16(StateReader *r) {
    uint8_t b[2] = {0, 0};
    sr_bytes(r, b, 2u);
    return (uint16_t)((uint16_t)b[0] | ((uint16_t)b[1] << 8));
}

static uint32_t sr_u32(StateReader *r) {
    uint8_t b[4] = {0, 0, 0, 0};
    sr_bytes(r, b, 4u);
    return (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) |
           ((uint32_t)b[3] << 24);
}

static uint64_t sr_u64(StateReader *r) {
    uint32_t lo = sr_u32(r);
    uint32_t hi = sr_u32(r);
    return (uint64_t)lo | ((uint64_t)hi << 32);
}

static float sr_f32(StateReader *r) {
    uint32_t bits = sr_u32(r);
    float v;
    memcpy(&v, &bits, 4u);
    return v;
}

static double sr_f64(StateReader *r) {
    uint64_t bits = sr_u64(r);
    double v;
    memcpy(&v, &bits, 8u);
    return v;
}

/* Header layout (20 bytes):
 *   0..3  : Magic "DMGS"
 *   4..7  : Version (uint32 LE)
 *   8..11 : ROM CRC32 (uint32 LE)
 *  12..15 : Payload size (uint32 LE)
 *  16..19 : Payload CRC32 (uint32 LE)
 */
#define STATE_HEADER_SIZE 20u

GbResult gb_state_save_buffer(const Gb *gb, uint8_t **out_data, size_t *out_size) {
    if (!gb || !out_data || !out_size) {
        return GB_ERR_NULL;
    }

    StateWriter w;
    memset(&w, 0, sizeof(w));

    /* Reserve header */
    sw_u32(&w, GB_SAVESTATE_MAGIC);
    sw_u32(&w, GB_SAVESTATE_VERSION);
    sw_u32(&w, gb->cart_loaded ? gb->cart.rom_crc32 : 0u);
    sw_u32(&w, 0u); /* payload size placeholder */
    sw_u32(&w, 0u); /* payload crc placeholder */

    /* Timing */
    sw_u64(&w, gb->total_tcycles);
    sw_u32(&w, gb->step_tcycles);

    /* CPU */
    const GbCpu *c = &gb->cpu;
    sw_u8(&w, c->a); sw_u8(&w, c->f);
    sw_u8(&w, c->b); sw_u8(&w, c->c);
    sw_u8(&w, c->d); sw_u8(&w, c->e);
    sw_u8(&w, c->h); sw_u8(&w, c->l);
    sw_u16(&w, c->sp);
    sw_u16(&w, c->pc);
    sw_bool(&w, c->ime);
    sw_u8(&w, c->ime_delay);
    sw_bool(&w, c->halted);
    sw_bool(&w, c->halt_bug);
    sw_bool(&w, c->stopped);
    sw_bool(&w, c->locked);
    sw_u8(&w, c->last_opcode);

    /* MMU */
    const GbMmu *m = &gb->mmu;
    sw_bytes(&w, m->vram, sizeof(m->vram));
    sw_bytes(&w, m->wram, sizeof(m->wram));
    sw_bytes(&w, m->oam, sizeof(m->oam));
    sw_bytes(&w, m->hram, sizeof(m->hram));
    sw_u8(&w, m->ie_reg);
    sw_u8(&w, m->if_reg);
    sw_bool(&w, m->boot_rom_enabled);
    sw_bool(&w, m->dma.active);
    sw_bool(&w, m->dma.pending);
    sw_u8(&w, m->dma.delay);
    sw_u8(&w, m->dma.src_high);
    sw_u8(&w, m->dma.index);
    sw_bool(&w, m->dma.restart_pending);
    sw_u8(&w, m->dma.restart_delay);
    sw_u8(&w, m->dma.restart_src_high);
    sw_bool(&w, m->dma.bus_locked);

    /* Timer */
    const GbTimer *t = &gb->timer;
    sw_u16(&w, t->div_counter);
    sw_u8(&w, t->tima);
    sw_u8(&w, t->tma);
    sw_u8(&w, t->tac);
    sw_bool(&w, t->overflow_pending);
    sw_bool(&w, t->reloading);
    sw_u8(&w, t->overflow_dots);
    sw_bool(&w, t->prev_mux_bit);
    sw_bool(&w, t->apu_div_prev);

    /* Serial */
    const GbSerial *s = &gb->serial;
    sw_u8(&w, s->sb);
    sw_u8(&w, s->sc);
    sw_bool(&w, s->transferring);
    sw_bool(&w, s->div_bit_prev);
    sw_u8(&w, s->bits_shifted);

    /* Joypad */
    const GbJoypad *jp = &gb->joypad;
    sw_u8(&w, jp->select);
    sw_u8(&w, jp->button_mask);
    sw_u8(&w, jp->last_low);

    /* PPU */
    const GbPpu *p = &gb->ppu;
    sw_u8(&w, p->lcdc); sw_u8(&w, p->stat);
    sw_u8(&w, p->scy);  sw_u8(&w, p->scx);
    sw_u8(&w, p->ly);   sw_u8(&w, p->lyc);
    sw_u8(&w, p->bgp);  sw_u8(&w, p->obp0); sw_u8(&w, p->obp1);
    sw_u8(&w, p->wy);   sw_u8(&w, p->wx);
    sw_u8(&w, (uint8_t)p->mode);
    sw_u16(&w, p->dot);
    sw_bool(&w, p->stat_irq_line);
    sw_bool(&w, p->lcd_just_enabled);
    sw_bool(&w, p->line153_quirk);
    sw_bool(&w, p->frame_ready);
    sw_bool(&w, p->wy_triggered);
    sw_bool(&w, p->window_active);
    sw_u8(&w, p->win_line);
    sw_bool(&w, p->window_drew_line);
    sw_u8(&w, p->sprite_count);
    for (int i = 0; i < 10; ++i) {
        sw_u8(&w, p->scan_sprites[i].y);
        sw_u8(&w, p->scan_sprites[i].x);
        sw_u8(&w, p->scan_sprites[i].tile);
        sw_u8(&w, p->scan_sprites[i].attr);
        sw_u8(&w, p->scan_sprites[i].oam_idx);
        sw_bool(&w, p->scan_sprites[i].fetched);
    }
    sw_u8(&w, p->bg_head);
    sw_u8(&w, p->bg_len);
    for (int i = 0; i < 16; ++i) {
        sw_u8(&w, p->bg_fifo[i].color);
    }
    sw_u8(&w, p->obj_head);
    sw_u8(&w, p->obj_len);
    for (int i = 0; i < 16; ++i) {
        sw_u8(&w, p->obj_fifo[i].color);
        sw_u8(&w, p->obj_fifo[i].palette);
        sw_u8(&w, p->obj_fifo[i].bg_prio);
        sw_u8(&w, p->obj_fifo[i].oam_x);
        sw_u8(&w, p->obj_fifo[i].oam_idx);
    }
    sw_u8(&w, (uint8_t)p->fetch_state);
    sw_u8(&w, p->fetch_dot);
    sw_u8(&w, p->fetch_x);
    sw_u8(&w, p->fetch_tile);
    sw_u8(&w, p->fetch_lo);
    sw_u8(&w, p->fetch_hi);
    sw_u8(&w, p->scx_discard);
    sw_u8(&w, p->pixel_x);
    sw_bool(&w, p->sprite_fetching);
    sw_u8(&w, p->active_sprite);
    sw_u8(&w, p->sprite_fetch_dot);
    sw_u8(&w, p->sprite_fetch_lo);
    sw_u8(&w, p->sprite_fetch_hi);
    sw_bytes(&w, p->shade_fb, sizeof(p->shade_fb));
    sw_u64(&w, p->frame_count);

    /* APU */
    const GbApu *a = &gb->apu;
    sw_u8(&w, a->ch1.nr10); sw_u8(&w, a->ch1.nr11); sw_u8(&w, a->ch1.nr12);
    sw_u8(&w, a->ch1.nr13); sw_u8(&w, a->ch1.nr14);
    sw_bool(&w, a->ch1.enabled); sw_bool(&w, a->ch1.dac_enabled);
    sw_u16(&w, a->ch1.timer); sw_u8(&w, a->ch1.duty_pos);
    sw_u16(&w, a->ch1.length_counter); sw_u8(&w, a->ch1.volume);
    sw_u8(&w, a->ch1.env_timer); sw_bool(&w, a->ch1.env_active);
    sw_u16(&w, a->ch1.sweep_shadow); sw_u8(&w, a->ch1.sweep_timer);
    sw_bool(&w, a->ch1.sweep_enabled); sw_bool(&w, a->ch1.sweep_neg_used);

    sw_u8(&w, a->ch2.nr21); sw_u8(&w, a->ch2.nr22); sw_u8(&w, a->ch2.nr23); sw_u8(&w, a->ch2.nr24);
    sw_bool(&w, a->ch2.enabled); sw_bool(&w, a->ch2.dac_enabled);
    sw_u16(&w, a->ch2.timer); sw_u8(&w, a->ch2.duty_pos);
    sw_u16(&w, a->ch2.length_counter); sw_u8(&w, a->ch2.volume);
    sw_u8(&w, a->ch2.env_timer); sw_bool(&w, a->ch2.env_active);

    sw_u8(&w, a->ch3.nr30); sw_u8(&w, a->ch3.nr31); sw_u8(&w, a->ch3.nr32);
    sw_u8(&w, a->ch3.nr33); sw_u8(&w, a->ch3.nr34);
    sw_bool(&w, a->ch3.enabled); sw_bool(&w, a->ch3.dac_enabled);
    sw_u16(&w, a->ch3.timer); sw_u8(&w, a->ch3.pos);
    sw_u8(&w, a->ch3.sample_buffer); sw_u16(&w, a->ch3.length_counter);
    sw_bytes(&w, a->ch3.wave_ram, sizeof(a->ch3.wave_ram));
    sw_u8(&w, a->ch3.last_access_ticks);

    sw_u8(&w, a->ch4.nr41); sw_u8(&w, a->ch4.nr42); sw_u8(&w, a->ch4.nr43); sw_u8(&w, a->ch4.nr44);
    sw_bool(&w, a->ch4.enabled); sw_bool(&w, a->ch4.dac_enabled);
    sw_u32(&w, a->ch4.timer); sw_u16(&w, a->ch4.lfsr);
    sw_u16(&w, a->ch4.length_counter); sw_u8(&w, a->ch4.volume);
    sw_u8(&w, a->ch4.env_timer); sw_bool(&w, a->ch4.env_active);

    sw_u8(&w, a->nr50); sw_u8(&w, a->nr51); sw_u8(&w, a->nr52);
    sw_bool(&w, a->powered);
    sw_u8(&w, a->frame_seq_step);
    sw_f64(&w, a->sample_accum_l);
    sw_f64(&w, a->sample_accum_r);
    sw_u32(&w, a->sample_accum_count);
    sw_u32(&w, a->sample_phase);
    sw_f32(&w, a->hp_cap_l);
    sw_f32(&w, a->hp_cap_r);

    /* Cartridge MBC & RAM & RTC */
    const GbCart *ct = &gb->cart;
    sw_bool(&w, ct->ram_enabled);
    sw_u16(&w, ct->rom_bank);
    sw_u8(&w, ct->ram_bank);
    sw_u8(&w, ct->banking_mode);
    sw_bool(&w, ct->rumble_on);
    sw_u32(&w, (uint32_t)ct->ram_size);
    if (ct->ram && ct->ram_size > 0u) {
        sw_bytes(&w, ct->ram, ct->ram_size);
    }
    sw_u8(&w, ct->rtc.sec);
    sw_u8(&w, ct->rtc.min);
    sw_u8(&w, ct->rtc.hour);
    sw_u8(&w, ct->rtc.day_low);
    sw_u8(&w, ct->rtc.day_high);
    sw_u8(&w, ct->rtc.latch_sec);
    sw_u8(&w, ct->rtc.latch_min);
    sw_u8(&w, ct->rtc.latch_hour);
    sw_u8(&w, ct->rtc.latch_day_low);
    sw_u8(&w, ct->rtc.latch_day_high);
    sw_u8(&w, ct->rtc.latch_state);
    sw_u64(&w, (uint64_t)ct->rtc.last_time);

    if (w.oom) {
        free(w.buf);
        return GB_ERR_NOMEM;
    }

    uint32_t payload_size = (uint32_t)(w.len - STATE_HEADER_SIZE);
    uint32_t payload_crc = gb_crc32(w.buf + STATE_HEADER_SIZE, payload_size);
    uint8_t sz_b[4] = {
        (uint8_t)(payload_size & 0xFFu),
        (uint8_t)((payload_size >> 8) & 0xFFu),
        (uint8_t)((payload_size >> 16) & 0xFFu),
        (uint8_t)((payload_size >> 24) & 0xFFu),
    };
    uint8_t crc_b[4] = {
        (uint8_t)(payload_crc & 0xFFu),
        (uint8_t)((payload_crc >> 8) & 0xFFu),
        (uint8_t)((payload_crc >> 16) & 0xFFu),
        (uint8_t)((payload_crc >> 24) & 0xFFu),
    };
    memcpy(w.buf + 12u, sz_b, 4u);
    memcpy(w.buf + 16u, crc_b, 4u);

    *out_data = w.buf;
    *out_size = w.len;
    return GB_OK;
}

GbResult gb_state_load_buffer(Gb *gb, const uint8_t *data, size_t size) {
    if (!gb || !data) {
        return GB_ERR_NULL;
    }
    if (size < STATE_HEADER_SIZE) {
        return GB_ERR_INVALID_STATE;
    }

    StateReader r = {data, size, 0u, false};
    uint32_t magic = sr_u32(&r);
    uint32_t version = sr_u32(&r);
    uint32_t rom_crc = sr_u32(&r);
    uint32_t payload_size = sr_u32(&r);
    uint32_t payload_crc = sr_u32(&r);

    if (magic != GB_SAVESTATE_MAGIC || version != GB_SAVESTATE_VERSION) {
        return GB_ERR_INVALID_STATE;
    }
    if (gb->cart_loaded && rom_crc != gb->cart.rom_crc32) {
        return GB_ERR_STATE_MISMATCH;
    }
    if (size != (size_t)STATE_HEADER_SIZE + (size_t)payload_size) {
        return GB_ERR_STATE_CORRUPT;
    }
    if (gb_crc32(data + STATE_HEADER_SIZE, payload_size) != payload_crc) {
        return GB_ERR_STATE_CORRUPT;
    }

    gb->total_tcycles = sr_u64(&r);
    gb->step_tcycles = sr_u32(&r);

    /* CPU */
    GbCpu *c = &gb->cpu;
    c->a = sr_u8(&r); c->f = sr_u8(&r) & 0xF0u;
    c->b = sr_u8(&r); c->c = sr_u8(&r);
    c->d = sr_u8(&r); c->e = sr_u8(&r);
    c->h = sr_u8(&r); c->l = sr_u8(&r);
    c->sp = sr_u16(&r);
    c->pc = sr_u16(&r);
    c->ime = sr_bool(&r);
    c->ime_delay = sr_u8(&r);
    c->halted = sr_bool(&r);
    c->halt_bug = sr_bool(&r);
    c->stopped = sr_bool(&r);
    c->locked = sr_bool(&r);
    c->last_opcode = sr_u8(&r);

    /* MMU */
    GbMmu *m = &gb->mmu;
    sr_bytes(&r, m->vram, sizeof(m->vram));
    sr_bytes(&r, m->wram, sizeof(m->wram));
    sr_bytes(&r, m->oam, sizeof(m->oam));
    sr_bytes(&r, m->hram, sizeof(m->hram));
    m->ie_reg = sr_u8(&r);
    m->if_reg = sr_u8(&r) & 0x1Fu;
    m->boot_rom_enabled = sr_bool(&r) && m->has_boot_rom;
    m->dma.active = sr_bool(&r);
    m->dma.pending = sr_bool(&r);
    m->dma.delay = sr_u8(&r);
    m->dma.src_high = sr_u8(&r);
    m->dma.index = sr_u8(&r);
    m->dma.restart_pending = sr_bool(&r);
    m->dma.restart_delay = sr_u8(&r);
    m->dma.restart_src_high = sr_u8(&r);
    m->dma.bus_locked = sr_bool(&r);

    /* Timer */
    GbTimer *t = &gb->timer;
    t->div_counter = sr_u16(&r);
    t->tima = sr_u8(&r);
    t->tma = sr_u8(&r);
    t->tac = sr_u8(&r) & 0x07u;
    t->overflow_pending = sr_bool(&r);
    t->reloading = sr_bool(&r);
    t->overflow_dots = sr_u8(&r);
    t->prev_mux_bit = sr_bool(&r);
    t->apu_div_prev = sr_bool(&r);

    /* Serial */
    GbSerial *s = &gb->serial;
    s->sb = sr_u8(&r);
    s->sc = sr_u8(&r);
    s->transferring = sr_bool(&r);
    s->div_bit_prev = sr_bool(&r);
    s->bits_shifted = sr_u8(&r);

    /* Joypad */
    GbJoypad *jp = &gb->joypad;
    jp->select = sr_u8(&r) & 0x30u;
    jp->button_mask = sr_u8(&r);
    jp->last_low = sr_u8(&r) & 0x0Fu;

    /* PPU */
    GbPpu *p = &gb->ppu;
    p->lcdc = sr_u8(&r); p->stat = sr_u8(&r);
    p->scy = sr_u8(&r);  p->scx = sr_u8(&r);
    p->ly = sr_u8(&r);   p->lyc = sr_u8(&r);
    p->bgp = sr_u8(&r);  p->obp0 = sr_u8(&r); p->obp1 = sr_u8(&r);
    p->wy = sr_u8(&r);   p->wx = sr_u8(&r);
    p->mode = (GbPpuMode)(sr_u8(&r) & 3u);
    p->dot = sr_u16(&r);
    p->stat_irq_line = sr_bool(&r);
    p->lcd_just_enabled = sr_bool(&r);
    p->line153_quirk = sr_bool(&r);
    p->frame_ready = sr_bool(&r);
    p->wy_triggered = sr_bool(&r);
    p->window_active = sr_bool(&r);
    p->win_line = sr_u8(&r);
    p->window_drew_line = sr_bool(&r);
    p->sprite_count = sr_u8(&r);
    if (p->sprite_count > 10u) {
        return GB_ERR_STATE_CORRUPT;
    }
    for (int i = 0; i < 10; ++i) {
        p->scan_sprites[i].y = sr_u8(&r);
        p->scan_sprites[i].x = sr_u8(&r);
        p->scan_sprites[i].tile = sr_u8(&r);
        p->scan_sprites[i].attr = sr_u8(&r);
        p->scan_sprites[i].oam_idx = sr_u8(&r);
        p->scan_sprites[i].fetched = sr_bool(&r);
    }
    p->bg_head = sr_u8(&r) & 15u;
    p->bg_len = sr_u8(&r);
    if (p->bg_len > 16u) {
        return GB_ERR_STATE_CORRUPT;
    }
    for (int i = 0; i < 16; ++i) {
        p->bg_fifo[i].color = sr_u8(&r) & 3u;
    }
    p->obj_head = sr_u8(&r) & 15u;
    p->obj_len = sr_u8(&r);
    if (p->obj_len > 16u) {
        return GB_ERR_STATE_CORRUPT;
    }
    for (int i = 0; i < 16; ++i) {
        p->obj_fifo[i].color = sr_u8(&r) & 3u;
        p->obj_fifo[i].palette = sr_u8(&r) & 1u;
        p->obj_fifo[i].bg_prio = sr_u8(&r) & 1u;
        p->obj_fifo[i].oam_x = sr_u8(&r);
        p->obj_fifo[i].oam_idx = sr_u8(&r);
    }
    uint8_t fs = sr_u8(&r);
    if (fs > GB_FETCH_PUSH) {
        return GB_ERR_STATE_CORRUPT;
    }
    p->fetch_state = (GbFetchState)fs;
    p->fetch_dot = sr_u8(&r);
    p->fetch_x = sr_u8(&r);
    p->fetch_tile = sr_u8(&r);
    p->fetch_lo = sr_u8(&r);
    p->fetch_hi = sr_u8(&r);
    p->scx_discard = sr_u8(&r);
    p->pixel_x = sr_u8(&r);
    p->sprite_fetching = sr_bool(&r);
    p->active_sprite = sr_u8(&r);
    p->sprite_fetch_dot = sr_u8(&r);
    p->sprite_fetch_lo = sr_u8(&r);
    p->sprite_fetch_hi = sr_u8(&r);
    sr_bytes(&r, p->shade_fb, sizeof(p->shade_fb));
    p->frame_count = sr_u64(&r);
    gb_ppu_refresh_argb(p);

    /* APU */
    GbApu *a = &gb->apu;
    a->ch1.nr10 = sr_u8(&r); a->ch1.nr11 = sr_u8(&r); a->ch1.nr12 = sr_u8(&r);
    a->ch1.nr13 = sr_u8(&r); a->ch1.nr14 = sr_u8(&r);
    a->ch1.enabled = sr_bool(&r); a->ch1.dac_enabled = sr_bool(&r);
    a->ch1.timer = sr_u16(&r); a->ch1.duty_pos = sr_u8(&r) & 7u;
    a->ch1.length_counter = sr_u16(&r); a->ch1.volume = sr_u8(&r) & 0x0Fu;
    a->ch1.env_timer = sr_u8(&r); a->ch1.env_active = sr_bool(&r);
    a->ch1.sweep_shadow = sr_u16(&r); a->ch1.sweep_timer = sr_u8(&r);
    a->ch1.sweep_enabled = sr_bool(&r); a->ch1.sweep_neg_used = sr_bool(&r);

    a->ch2.nr21 = sr_u8(&r); a->ch2.nr22 = sr_u8(&r); a->ch2.nr23 = sr_u8(&r); a->ch2.nr24 = sr_u8(&r);
    a->ch2.enabled = sr_bool(&r); a->ch2.dac_enabled = sr_bool(&r);
    a->ch2.timer = sr_u16(&r); a->ch2.duty_pos = sr_u8(&r) & 7u;
    a->ch2.length_counter = sr_u16(&r); a->ch2.volume = sr_u8(&r) & 0x0Fu;
    a->ch2.env_timer = sr_u8(&r); a->ch2.env_active = sr_bool(&r);

    a->ch3.nr30 = sr_u8(&r); a->ch3.nr31 = sr_u8(&r); a->ch3.nr32 = sr_u8(&r);
    a->ch3.nr33 = sr_u8(&r); a->ch3.nr34 = sr_u8(&r);
    a->ch3.enabled = sr_bool(&r); a->ch3.dac_enabled = sr_bool(&r);
    a->ch3.timer = sr_u16(&r); a->ch3.pos = sr_u8(&r) & 31u;
    a->ch3.sample_buffer = sr_u8(&r); a->ch3.length_counter = sr_u16(&r);
    sr_bytes(&r, a->ch3.wave_ram, sizeof(a->ch3.wave_ram));
    a->ch3.last_access_ticks = sr_u8(&r);

    a->ch4.nr41 = sr_u8(&r); a->ch4.nr42 = sr_u8(&r); a->ch4.nr43 = sr_u8(&r); a->ch4.nr44 = sr_u8(&r);
    a->ch4.enabled = sr_bool(&r); a->ch4.dac_enabled = sr_bool(&r);
    a->ch4.timer = sr_u32(&r); a->ch4.lfsr = sr_u16(&r);
    a->ch4.length_counter = sr_u16(&r); a->ch4.volume = sr_u8(&r) & 0x0Fu;
    a->ch4.env_timer = sr_u8(&r); a->ch4.env_active = sr_bool(&r);

    a->nr50 = sr_u8(&r); a->nr51 = sr_u8(&r); a->nr52 = sr_u8(&r);
    a->powered = sr_bool(&r);
    a->frame_seq_step = sr_u8(&r) & 7u;
    a->sample_accum_l = sr_f64(&r);
    a->sample_accum_r = sr_f64(&r);
    a->sample_accum_count = sr_u32(&r);
    a->sample_phase = sr_u32(&r);
    a->hp_cap_l = sr_f32(&r);
    a->hp_cap_r = sr_f32(&r);
    a->batch_frames = 0u;

    /* Cartridge MBC & RAM & RTC */
    GbCart *ct = &gb->cart;
    ct->ram_enabled = sr_bool(&r);
    ct->rom_bank = sr_u16(&r);
    ct->ram_bank = sr_u8(&r);
    ct->banking_mode = sr_u8(&r) & 1u;
    ct->rumble_on = sr_bool(&r);
    uint32_t saved_ram_size = sr_u32(&r);
    if (saved_ram_size != (uint32_t)ct->ram_size) {
        return GB_ERR_STATE_MISMATCH;
    }
    if (saved_ram_size > 0u) {
        sr_bytes(&r, ct->ram, saved_ram_size);
    }
    ct->rtc.sec = sr_u8(&r);
    ct->rtc.min = sr_u8(&r);
    ct->rtc.hour = sr_u8(&r);
    ct->rtc.day_low = sr_u8(&r);
    ct->rtc.day_high = sr_u8(&r);
    ct->rtc.latch_sec = sr_u8(&r);
    ct->rtc.latch_min = sr_u8(&r);
    ct->rtc.latch_hour = sr_u8(&r);
    ct->rtc.latch_day_low = sr_u8(&r);
    ct->rtc.latch_day_high = sr_u8(&r);
    ct->rtc.latch_state = sr_u8(&r);
    ct->rtc.last_time = (int64_t)sr_u64(&r);
    ct->ram_dirty = true;

    if (r.err || r.pos != size) {
        return GB_ERR_STATE_CORRUPT;
    }
    return GB_OK;
}

GbResult gb_state_save_file(const Gb *gb, const char *path) {
    if (!gb || !path) {
        return GB_ERR_NULL;
    }
    uint8_t *buf = NULL;
    size_t sz = 0u;
    GbResult res = gb_state_save_buffer(gb, &buf, &sz);
    if (res != GB_OK) {
        return res;
    }

    FILE *fp = fopen(path, "wb");
    if (!fp) {
        free(buf);
        return GB_ERR_IO;
    }
    size_t written = fwrite(buf, 1, sz, fp);
    int c = fclose(fp);
    free(buf);
    return (written == sz && c == 0) ? GB_OK : GB_ERR_IO;
}

GbResult gb_state_load_file(Gb *gb, const char *path) {
    if (!gb || !path) {
        return GB_ERR_NULL;
    }
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        return GB_ERR_IO;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return GB_ERR_IO;
    }
    long len = ftell(fp);
    if (len < (long)STATE_HEADER_SIZE || len > 4L * 1024L * 1024L) {
        fclose(fp);
        return GB_ERR_INVALID_STATE;
    }
    if (fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return GB_ERR_IO;
    }
    uint8_t *buf = (uint8_t *)malloc((size_t)len);
    if (!buf) {
        fclose(fp);
        return GB_ERR_NOMEM;
    }
    size_t n = fread(buf, 1, (size_t)len, fp);
    fclose(fp);
    if (n != (size_t)len) {
        free(buf);
        return GB_ERR_IO;
    }
    GbResult res = gb_state_load_buffer(gb, buf, (size_t)len);
    free(buf);
    return res;
}
