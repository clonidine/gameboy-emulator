#ifndef DMGCORE_SPLASH_H
#define DMGCORE_SPLASH_H

#include <stdint.h>

void splash_render(uint32_t *argb_fb, const uint32_t palette[4], uint32_t tick);

#endif /* DMGCORE_SPLASH_H */
