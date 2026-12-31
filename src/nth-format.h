#pragma once
#include <stdint.h>
#define NTH_BASE_BYTES (4 + 240 * 320 * 3 * 2)
#define NTH_V3_MAGIC 0x3348544e
// Optional fixed-size extension. Keep the existing wallpaper/menu pair readable.
struct nth_style {
    uint32_t magic, ink, title, mask;
    unsigned char icons[9][50][50][4];
};

// Optional selected grid artwork follows the old cache, grouped by menu item.
#define NTH_FOCUS_MAGIC 0x31434f46
#define NTH_FOCUS_LIMIT 32
struct nth_focus_header {
    uint32_t magic, count[9];
};
struct nth_frame {
    uint32_t ms;
    unsigned char rgba[58][58][4];
};
#define NTH_CACHE_BYTES (NTH_BASE_BYTES+sizeof(struct nth_style))
#define NTH_FOCUS_BYTES(n) (NTH_CACHE_BYTES+sizeof(struct nth_focus_header)+(n)*sizeof(struct nth_frame))
