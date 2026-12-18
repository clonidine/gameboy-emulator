#ifndef DMGCORE_GB_TYPES_H
#define DMGCORE_GB_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define GB_CLOCK_HZ        4194304u
#define GB_MCYCLE_HZ       1048576u
#define GB_SCREEN_W        160
#define GB_SCREEN_H        144
#define GB_SCANLINE_DOTS   456u
#define GB_SCANLINES       154u
#define GB_FRAME_DOTS      (GB_SCANLINE_DOTS * GB_SCANLINES) /* 70224 */
#define GB_AUDIO_RATE      48000u

/* Interrupt flag bits (IF = 0xFF0F, IE = 0xFFFF) */
#define GB_IF_VBLANK       (1u << 0)
#define GB_IF_STAT         (1u << 1)
#define GB_IF_TIMER        (1u << 2)
#define GB_IF_SERIAL       (1u << 3)
#define GB_IF_JOYPAD       (1u << 4)

typedef enum GbButton {
    GB_BTN_RIGHT  = 0,
    GB_BTN_LEFT   = 1,
    GB_BTN_UP     = 2,
    GB_BTN_DOWN   = 3,
    GB_BTN_A      = 4,
    GB_BTN_B      = 5,
    GB_BTN_SELECT = 6,
    GB_BTN_START  = 7,
    GB_BTN_COUNT  = 8
} GbButton;

typedef enum GbResult {
    GB_OK = 0,
    GB_ERR_NULL = -1,
    GB_ERR_NOMEM = -2,
    GB_ERR_IO = -3,
    GB_ERR_INVALID_ROM = -4,
    GB_ERR_UNSUPPORTED_MBC = -5,
    GB_ERR_INVALID_STATE = -6,
    GB_ERR_STATE_MISMATCH = -7,
    GB_ERR_STATE_CORRUPT = -8
} GbResult;

typedef struct GbPalette {
    const char *name;
    uint32_t colors[4]; /* ARGB8888: shade 0 (lightest) .. shade 3 (darkest) */
} GbPalette;

typedef struct Gb Gb;

typedef void (*GbSerialCallback)(void *userdata, uint8_t byte);
typedef void (*GbAudioCallback)(void *userdata, const float *samples_lr, size_t frame_count);
typedef void (*GbBreakpointCallback)(void *userdata, Gb *gb, uint8_t opcode);
typedef int64_t (*GbClockCallback)(void *userdata);

const char *gb_result_string(GbResult res);

#endif /* DMGCORE_GB_TYPES_H */
