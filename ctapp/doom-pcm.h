#pragma once
#include <stdint.h>
enum { DOOM_FRAMES=1200 };
struct doom_pcm {
    int16_t samples[DOOM_FRAMES*2];
    uint32_t last;
};
