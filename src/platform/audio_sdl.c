#include "audio_sdl.h"

#include <string.h>

static void SDLCALL audio_callback(void *userdata, Uint8 *stream, int len) {
    AudioSdl *a = (AudioSdl *)userdata;
    float *out = (float *)stream;
    size_t count = (size_t)len / sizeof(float);

    int muted = SDL_AtomicGet(&a->muted);
    float gain = muted ? 0.0f : ((float)SDL_AtomicGet(&a->volume_pct) / 100.0f);

    uint32_t r = (uint32_t)SDL_AtomicGet(&a->read_pos);
    uint32_t w = (uint32_t)SDL_AtomicGet(&a->write_pos);
    uint32_t avail = w - r;

    size_t to_copy = count < (size_t)avail ? count : (size_t)avail;
    for (size_t i = 0; i < to_copy; ++i) {
        out[i] = a->ring[(r + (uint32_t)i) & (AUDIO_RING_FLOATS - 1u)] * gain;
    }
    for (size_t i = to_copy; i < count; ++i) {
        out[i] = 0.0f;
    }
    SDL_AtomicSet(&a->read_pos, (int)(r + (uint32_t)to_copy));
}

bool audio_sdl_init(AudioSdl *a, int sample_rate, int volume_pct, bool muted) {
    memset(a, 0, sizeof(*a));
    SDL_AtomicSet(&a->read_pos, 0);
    SDL_AtomicSet(&a->write_pos, 0);
    SDL_AtomicSet(&a->volume_pct, volume_pct);
    SDL_AtomicSet(&a->muted, muted ? 1 : 0);

    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = sample_rate;
    want.format = AUDIO_F32SYS;
    want.channels = 2;
    want.samples = 512;
    want.callback = audio_callback;
    want.userdata = a;

    a->dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (a->dev == 0) {
        a->ok = false;
        return false;
    }
    SDL_PauseAudioDevice(a->dev, 0);
    a->ok = true;
    return true;
}

void audio_sdl_shutdown(AudioSdl *a) {
    if (a->dev != 0) {
        SDL_CloseAudioDevice(a->dev);
        a->dev = 0;
    }
    a->ok = false;
}

void audio_sdl_set_volume(AudioSdl *a, int volume_pct, bool muted) {
    if (volume_pct < 0) volume_pct = 0;
    if (volume_pct > 100) volume_pct = 100;
    SDL_AtomicSet(&a->volume_pct, volume_pct);
    SDL_AtomicSet(&a->muted, muted ? 1 : 0);
}

void audio_sdl_push(void *userdata, const float *samples_lr, size_t frame_count) {
    AudioSdl *a = (AudioSdl *)userdata;
    if (!a || !a->ok || !samples_lr) {
        return;
    }
    size_t floats = frame_count * 2u;
    uint32_t w = (uint32_t)SDL_AtomicGet(&a->write_pos);
    uint32_t r = (uint32_t)SDL_AtomicGet(&a->read_pos);
    uint32_t used = w - r;
    uint32_t free_space = AUDIO_RING_FLOATS - used;
    if (floats > free_space) {
        floats = free_space;
    }
    for (size_t i = 0; i < floats; ++i) {
        a->ring[(w + (uint32_t)i) & (AUDIO_RING_FLOATS - 1u)] = samples_lr[i];
    }
    SDL_AtomicSet(&a->write_pos, (int)(w + (uint32_t)floats));
}

size_t audio_sdl_queued_frames(const AudioSdl *a) {
    if (!a || !a->ok) {
        return 0u;
    }
    uint32_t w = (uint32_t)SDL_AtomicGet((SDL_atomic_t *)&a->write_pos);
    uint32_t r = (uint32_t)SDL_AtomicGet((SDL_atomic_t *)&a->read_pos);
    return (size_t)(w - r) / 2u;
}

void audio_sdl_clear(AudioSdl *a) {
    if (!a || !a->ok) {
        return;
    }
    SDL_LockAudioDevice(a->dev);
    SDL_AtomicSet(&a->read_pos, 0);
    SDL_AtomicSet(&a->write_pos, 0);
    SDL_UnlockAudioDevice(a->dev);
}
