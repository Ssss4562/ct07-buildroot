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

// CT Apps 2 keeps the original CTAPP/1 packet unchanged.
#include <string.h>
enum { CTA_NET=1, CTA_FS=2, CTA_CMD=4, CTA_SOUND=8, CTA_DOOM=16, CTA_TIMER=32 };
struct cta_v2 {
    struct cta_frame basic;
    uint16_t hz, ms;
    uint8_t game, terminal;
};
static inline int cta_permissions(const char *src) {
    const char *p=strchr(src,'\n');
    if (!p || strncmp(p+1,"-- caps ",8)) return -1;
    p+=9;
    int mask=0;
    while (*p && *p!='\n' && *p!='\r') {
        size_t n=strcspn(p," \r\n");
        if (n==3 && !memcmp(p,"net",3)) mask|=CTA_NET;
        else if (n==6 && !memcmp(p,"rootfs",6)) mask|=CTA_FS;
        else if (n==7 && !memcmp(p,"console",7)) mask|=CTA_CMD;
        else if (n==5 && !memcmp(p,"sound",5)) mask|=CTA_SOUND;
        else if (n==4 && !memcmp(p,"doom",4)) mask|=CTA_DOOM;
        else if (n==5 && !memcmp(p,"timer",5)) mask|=CTA_TIMER;
        else if (n) return -1;
        p+=n;
        if (*p==' ') p++;
    }
    if (mask & ~CTA_TIMER) mask &= ~CTA_TIMER;
    return *p && mask ? mask : -1;
}
