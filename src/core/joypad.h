#ifndef DMGCORE_JOYPAD_H
#define DMGCORE_JOYPAD_H

#include "gb_types.h"

typedef struct GbJoypad {
    uint8_t select;      /* Bits 4 and 5 of 0xFF00 (active low selection) */
    uint8_t button_mask; /* Bit set = pressed (indexed by GbButton) */
    uint8_t last_low;    /* Previous low nibble output for falling-edge IRQ */
} GbJoypad;

void gb_joypad_init(GbJoypad *jp);
uint8_t gb_joypad_read(const GbJoypad *jp);
void gb_joypad_write(Gb *gb, uint8_t value);
void gb_joypad_set_button(Gb *gb, GbButton btn, bool pressed);

#endif /* DMGCORE_JOYPAD_H */
