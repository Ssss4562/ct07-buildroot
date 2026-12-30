#pragma once
#include <stdint.h>
enum {
    FM_LOW = 875,
    FM_HIGH = 1080,
    FM_NEXT = -1,
    FM_PREV = -2,
    FM_SCAN = -3,
    FM_CANCEL = -4,
    FM_OUTPUT = -5,
    FM_RECORD = -6,
    FM_END_RECORD = -7,
    FM_COUNT = FM_HIGH - FM_LOW + 1
};
struct fm_status {
    int freq, level, rssi, seeking;
    uint16_t missed, speaker;
    int scanned, count, stations[FM_COUNT];
    int recording, seconds, saved;
    char filename[80];
};
static inline int fm_valid(int f) { return f >= FM_LOW && f <= FM_HIGH; }
static inline int fm_step(int f, int direction) {
    f += direction;
    return f > FM_HIGH ? FM_LOW : f < FM_LOW ? FM_HIGH : f;
}
