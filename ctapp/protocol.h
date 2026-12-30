#pragma once
#include <stdint.h>
#define CTA_MAX 64
#define CTA_SIZE 65536
struct cta_item {
    int16_t x, y, w, h;
    uint32_t rgb;
    uint8_t text, font, centered;
    char str[100];
};
struct cta_frame {
    char title[64], left[24], ok[24];
    uint32_t bg, count;
    struct cta_item item[CTA_MAX];
};
