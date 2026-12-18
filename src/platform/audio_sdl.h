#ifndef DMGCORE_AUDIO_SDL_H
#define DMGCORE_AUDIO_SDL_H

#include <SDL.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define AUDIO_RING_FLOATS 16384u /* Power of 2: 8192 stereo frames (~170 ms @ 48 kHz) */

typedef struct AudioSdl {
    SDL_AudioDeviceID dev;
    float ring[AUDIO_RING_FLOATS];
    SDL_atomic_t read_pos;
    SDL_atomic_t write_pos;
    SDL_atomic_t volume_pct; /* 0..100 */
    SDL_atomic_t muted;      /* 0 or 1 */
    bool ok;
} AudioSdl;

bool audio_sdl_init(AudioSdl *a, int sample_rate, int volume_pct, bool muted);
void audio_sdl_shutdown(AudioSdl *a);
void audio_sdl_set_volume(AudioSdl *a, int volume_pct, bool muted);
void audio_sdl_push(void *userdata, const float *samples_lr, size_t frame_count);
size_t audio_sdl_queued_frames(const AudioSdl *a);
void audio_sdl_clear(AudioSdl *a);

#endif /* DMGCORE_AUDIO_SDL_H */
