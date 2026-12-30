#pragma once
#include <stdint.h>
enum { COVER_SIDE = 96 };
// One seqpacket per update. A progress-only packet omits pixels.
struct play_status {
    int32_t elapsed, length, paused, video;
    int32_t width, height, seek_failed;
};
struct play_frame {
    struct play_status status;
    uint16_t rgb[240 * 320];
};
