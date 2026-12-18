#ifndef DMGCORE_TIMER_H
#define DMGCORE_TIMER_H

#include "gb_types.h"

typedef struct GbTimer {
    uint16_t div_counter;   /* 16-bit internal counter; DIV = div_counter >> 8 */
    uint8_t tima;           /* 0xFF05 */
    uint8_t tma;            /* 0xFF06 */
    uint8_t tac;            /* 0xFF07 (low 3 bits) */
    bool overflow_pending;  /* True during the 4 T-cycle delay between overflow and reload */
    bool reloading;         /* True during the 4 T-cycle cycle while TMA is loaded into TIMA */
    uint8_t overflow_dots;  /* Counts down 4..0 T-cycles */
    bool prev_mux_bit;      /* Cached output of (TAC enable & selected DIV bit) */
    bool apu_div_prev;      /* Previous bit 12 state for APU frame sequencer (512 Hz) */
} GbTimer;

void gb_timer_init(GbTimer *t, bool skip_boot_rom);
void gb_timer_tick_tcycle(Gb *gb);
uint8_t gb_timer_read(const GbTimer *t, uint16_t addr);
void gb_timer_write(Gb *gb, uint16_t addr, uint8_t value);

#endif /* DMGCORE_TIMER_H */
