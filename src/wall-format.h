#pragma once
#include <stdint.h>
// 240 x 320 RGB565, little-endian on CT07. No heap allocation during playback.
#define WALL_MAX 180
struct wall_frame {
    uint32_t delay;
    uint16_t pixels[320][240];
};
