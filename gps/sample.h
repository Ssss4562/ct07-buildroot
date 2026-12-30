#pragma once
#include <stdint.h>
struct gps_sample {
    uint32_t epochs;
    int channels, usable, valid, used, eph;
    unsigned char strength[12];
    double lat, lon, alt, hdop;
};
