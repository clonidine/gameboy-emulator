#ifndef DMGCORE_SERIAL_H
#define DMGCORE_SERIAL_H

#include "gb_types.h"

typedef struct GbSerial {
    uint8_t sb;             /* 0xFF01 */
    uint8_t sc;             /* 0xFF02 (bits 0 and 7) */
    bool transferring;
    uint16_t clock_counter; /* Counts T-cycles toward 512 per bit */
    uint8_t bits_shifted;
    GbSerialCallback callback;
    void *userdata;
} GbSerial;

void gb_serial_init(GbSerial *s);
void gb_serial_tick_mcycle(Gb *gb);
uint8_t gb_serial_read(const GbSerial *s, uint16_t addr);
void gb_serial_write(GbSerial *s, uint16_t addr, uint8_t value);

#endif /* DMGCORE_SERIAL_H */
