#include "gb.h"

/* Selected bit positions in 16-bit div_counter for TAC clock select 0..3 */
static const uint8_t TIMA_DIV_BIT[4] = {9u, 3u, 5u, 7u};

static bool timer_mux_bit(const GbTimer *t) {
    if ((t->tac & 0x04u) == 0) {
        return false;
    }
    return ((t->div_counter >> TIMA_DIV_BIT[t->tac & 0x03u]) & 1u) != 0;
}

static void timer_increment_tima(GbTimer *t) {
    if (t->tima == 0xFFu) {
        t->tima = 0x00u;
        t->overflow_pending = true;
        t->overflow_dots = 4u;
    } else {
        t->tima++;
    }
}

static void timer_check_edges(Gb *gb) {
    GbTimer *t = &gb->timer;
    bool cur = timer_mux_bit(t);
    if (t->prev_mux_bit && !cur) {
        timer_increment_tima(t);
    }
    t->prev_mux_bit = cur;

    /* APU frame sequencer clocks on falling edge of DIV bit 12 (512 Hz) */
    bool apu_cur = ((t->div_counter >> 12u) & 1u) != 0;
    if (t->apu_div_prev && !apu_cur) {
        gb_apu_clock_frame_sequencer(gb);
    }
    t->apu_div_prev = apu_cur;

    /* Serial internal clock (8192 Hz) clocks on falling edge of DIV bit 8 */
    bool ser_cur = ((t->div_counter >> 8u) & 1u) != 0;
    if (gb->serial.div_bit_prev && !ser_cur) {
        gb_serial_clock_bit(gb);
    }
    gb->serial.div_bit_prev = ser_cur;
}

void gb_timer_init(GbTimer *t, bool skip_boot_rom) {
    t->div_counter = skip_boot_rom ? 0xABC8u : 0x0000u;
    t->tima = 0x00u;
    t->tma = 0x00u;
    t->tac = 0x00u;
    t->overflow_pending = false;
    t->reloading = false;
    t->overflow_dots = 0u;
    t->prev_mux_bit = timer_mux_bit(t);
    t->apu_div_prev = ((t->div_counter >> 12u) & 1u) != 0;
}

void gb_timer_tick_tcycle(Gb *gb) {
    GbTimer *t = &gb->timer;

    if (t->reloading) {
        t->overflow_dots--;
        if (t->overflow_dots == 0) {
            t->reloading = false;
        }
    } else if (t->overflow_pending) {
        t->overflow_dots--;
        if (t->overflow_dots == 0) {
            t->overflow_pending = false;
            t->reloading = true;
            t->overflow_dots = 4u;
            t->tima = t->tma;
            gb_request_interrupt(gb, GB_IF_TIMER);
        }
    }

    t->div_counter = (uint16_t)(t->div_counter + 1u);
    timer_check_edges(gb);
}

uint8_t gb_timer_read(const GbTimer *t, uint16_t addr) {
    switch (addr) {
    case 0xFF04u: return (uint8_t)(t->div_counter >> 8);
    case 0xFF05u: return t->tima;
    case 0xFF06u: return t->tma;
    case 0xFF07u: return (uint8_t)(0xF8u | (t->tac & 0x07u));
    default:      return 0xFFu;
    }
}

void gb_timer_write(Gb *gb, uint16_t addr, uint8_t value) {
    GbTimer *t = &gb->timer;
    switch (addr) {
    case 0xFF04u:
        t->div_counter = 0u;
        timer_check_edges(gb);
        break;
    case 0xFF05u:
        /* Writing TIMA during reload window is ignored; during pending cancels reload/IRQ */
        if (t->reloading) {
            break;
        }
        t->tima = value;
        if (t->overflow_pending) {
            t->overflow_pending = false;
            t->overflow_dots = 0u;
        }
        break;
    case 0xFF06u:
        t->tma = value;
        /* Writing TMA during reload cycle also overwrites TIMA */
        if (t->reloading) {
            t->tima = value;
        }
        break;
    case 0xFF07u:
        t->tac = value & 0x07u;
        timer_check_edges(gb);
        break;
    default:
        break;
    }
}
