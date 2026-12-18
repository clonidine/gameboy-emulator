#ifndef DMGCORE_CPU_H
#define DMGCORE_CPU_H

#include "gb_types.h"

/* Flag bit positions in F register */
#define GB_FLAG_Z 0x80u
#define GB_FLAG_N 0x40u
#define GB_FLAG_H 0x20u
#define GB_FLAG_C 0x10u

typedef struct GbCpu {
    uint8_t a, f;
    uint8_t b, c;
    uint8_t d, e;
    uint8_t h, l;
    uint16_t sp;
    uint16_t pc;

    bool ime;
    uint8_t ime_delay; /* 2 after EI (ticks down to enable after NEXT instruction) */
    bool halted;
    bool halt_bug;
    bool stopped;
    bool locked;       /* Hit an illegal/undefined opcode */
    uint8_t last_opcode;

    GbBreakpointCallback bp_cb;
    void *bp_userdata;
    bool bp_on_ld_b_b; /* Optional hook for Mooneye test suite (opcode 0x40) */
} GbCpu;

void gb_cpu_init(GbCpu *cpu, bool skip_boot_rom);
uint32_t gb_cpu_step(Gb *gb); /* Executes one instruction or interrupt/halt step; returns T-cycles */

#endif /* DMGCORE_CPU_H */
