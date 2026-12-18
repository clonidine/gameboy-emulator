#ifndef DMGCORE_CRC32_H
#define DMGCORE_CRC32_H

#include <stddef.h>
#include <stdint.h>

uint32_t gb_crc32_update(uint32_t crc, const uint8_t *data, size_t len);
uint32_t gb_crc32(const uint8_t *data, size_t len);

#endif /* DMGCORE_CRC32_H */
