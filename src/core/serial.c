#include "gb.h"

void gb_serial_init(GbSerial *s) {
    s->sb = 0x00u;
    s->sc = 0x7Eu;
    s->transferring = false;
    s->clock_counter = 0u;
    s->bits_shifted = 0u;
}

void gb_serial_tick_mcycle(Gb *gb) {
    GbSerial *s = &gb->serial;
    if (!s->transferring || (s->sc & 0x01u) == 0) {
        return;
    }
    /* DMG internal clock: 8192 Hz = 1 bit every 512 T-cycles (128 M-cycles) */
    s->clock_counter = (uint16_t)(s->clock_counter + 4u);
    if (s->clock_counter >= 512u) {
        s->clock_counter -= 512u;
        /* No link partner attached -> incoming bit is 1 */
        s->sb = (uint8_t)((s->sb << 1) | 0x01u);
        s->bits_shifted++;
        if (s->bits_shifted >= 8u) {
            s->bits_shifted = 0u;
            s->transferring = false;
            s->sc &= 0x7Fu;
            gb_request_interrupt(gb, GB_IF_SERIAL);
        }
    }
}

uint8_t gb_serial_read(const GbSerial *s, uint16_t addr) {
    switch (addr) {
    case 0xFF01u: return s->sb;
    case 0xFF02u: return (uint8_t)(0x7Eu | (s->sc & 0x81u));
    default:      return 0xFFu;
    }
}

void gb_serial_write(GbSerial *s, uint16_t addr, uint8_t value) {
    switch (addr) {
    case 0xFF01u:
        s->sb = value;
        break;
    case 0xFF02u:
        s->sc = (uint8_t)(0x7Eu | (value & 0x81u));
        if ((value & 0x81u) == 0x81u) {
            if (!s->transferring) {
                s->transferring = true;
                s->clock_counter = 0u;
                s->bits_shifted = 0u;
                if (s->callback) {
                    s->callback(s->userdata, s->sb);
                }
            }
        } else {
            s->transferring = false;
            s->clock_counter = 0u;
            s->bits_shifted = 0u;
        }
        break;
    default:
        break;
    }
}
