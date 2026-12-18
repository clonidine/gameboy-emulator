#include "gb.h"

static uint8_t compute_low_nibble(const GbJoypad *jp) {
    uint8_t low = 0x0Fu;
    /* Bit 4 low = D-Pad selected */
    if ((jp->select & 0x10u) == 0) {
        if (jp->button_mask & (1u << GB_BTN_RIGHT))  low &= 0xFEu;
        if (jp->button_mask & (1u << GB_BTN_LEFT))   low &= 0xFDu;
        if (jp->button_mask & (1u << GB_BTN_UP))     low &= 0xFBu;
        if (jp->button_mask & (1u << GB_BTN_DOWN))   low &= 0xF7u;
    }
    /* Bit 5 low = Buttons selected */
    if ((jp->select & 0x20u) == 0) {
        if (jp->button_mask & (1u << GB_BTN_A))      low &= 0xFEu;
        if (jp->button_mask & (1u << GB_BTN_B))      low &= 0xFDu;
        if (jp->button_mask & (1u << GB_BTN_SELECT)) low &= 0xFBu;
        if (jp->button_mask & (1u << GB_BTN_START))  low &= 0xF7u;
    }
    return low;
}

static void update_joypad_irq(Gb *gb) {
    GbJoypad *jp = &gb->joypad;
    uint8_t cur = compute_low_nibble(jp);
    /* Falling edge on any of bits 0..3 requests joypad interrupt */
    if ((jp->last_low & (uint8_t)~cur) != 0) {
        gb_request_interrupt(gb, GB_IF_JOYPAD);
        gb->cpu.stopped = false;
    }
    jp->last_low = cur;
}

void gb_joypad_init(GbJoypad *jp) {
    jp->select = 0x00u; /* Post-boot DMG-ABC: P1 reads 0xCF */
    jp->button_mask = 0x00u;
    jp->last_low = 0x0Fu;
}

uint8_t gb_joypad_read(const GbJoypad *jp) {
    return (uint8_t)(0xC0u | (jp->select & 0x30u) | compute_low_nibble(jp));
}

void gb_joypad_write(Gb *gb, uint8_t value) {
    gb->joypad.select = value & 0x30u;
    update_joypad_irq(gb);
}

void gb_joypad_set_button(Gb *gb, GbButton btn, bool pressed) {
    if ((unsigned)btn >= GB_BTN_COUNT) {
        return;
    }
    if (pressed) {
        gb->joypad.button_mask |= (uint8_t)(1u << btn);
    } else {
        gb->joypad.button_mask &= (uint8_t)~(1u << btn);
    }
    update_joypad_irq(gb);
}
