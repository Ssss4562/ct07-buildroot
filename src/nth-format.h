#pragma once
#include <stdint.h>
#define NTH_BASE_BYTES (4 + 240 * 320 * 3 * 2)
#define NTH_V3_MAGIC 0x3348544e
// Optional fixed-size extension. Keep the existing wallpaper/menu pair readable.
struct nth_style {
    uint32_t magic, ink, title, mask;
    unsigned char icons[9][50][50][4];
};
