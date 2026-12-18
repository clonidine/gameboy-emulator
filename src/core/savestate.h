#ifndef DMGCORE_SAVESTATE_H
#define DMGCORE_SAVESTATE_H

#include "gb_types.h"

#define GB_SAVESTATE_MAGIC   0x53474D44u /* "DMGS" little-endian */
#define GB_SAVESTATE_VERSION 1u

GbResult gb_state_save_buffer(const Gb *gb, uint8_t **out_data, size_t *out_size);
GbResult gb_state_load_buffer(Gb *gb, const uint8_t *data, size_t size);

GbResult gb_state_save_file(const Gb *gb, const char *path);
GbResult gb_state_load_file(Gb *gb, const char *path);

#endif /* DMGCORE_SAVESTATE_H */
