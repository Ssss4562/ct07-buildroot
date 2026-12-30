#pragma once
#include "ussd.h"
#include <stdint.h>
#include <sys/stat.h>
#include <time.h>
// GSM 03.38 default alphabet and extension escape.
static unsigned gsm_char(int v, int esc) {
    static const uint16_t low[] = {64,  163, 36,  165, 232, 233, 249, 236, 242, 199, 10,
                                   216, 248, 13,  197, 229, 916, 95,  934, 915, 923, 937,
                                   928, 936, 931, 920, 926, 32,  198, 230, 223, 201};
    if (esc) {
        switch (v) {
        case 20:
            return '^';
        case 40:
            return '{';
        case 41:
            return '}';
        case 47:
            return '\\';
        case 60:
            return '[';
        case 61:
            return '~';
        case 62:
            return ']';
        case 64:
            return '|';
        case 101:
            return 8364;
        default:
            return '?';
        }
    }
    if (v < 32)
        return low[v];
    switch (v) {
    case 36:
        return 164;
    case 64:
        return 161;
    case 91:
        return 196;
    case 92:
        return 214;
    case 93:
        return 209;
    case 94:
        return 220;
    case 95:
        return 167;
    case 96:
        return 191;
    case 123:
        return 228;
    case 124:
        return 246;
    case 125:
        return 241;
    case 126:
        return 252;
    case 127:
        return 224;
    }
    return v;
}
static void unpack7(char *out, const uint8_t *p, int n, int start, int chars) {
    int esc = 0;
    for (int i = start; i < chars; i++) {
        int bit = i * 7, j = bit / 8;
        if (j >= n)
            break;
        int v = p[j];
        if (j + 1 < n)
            v |= p[j + 1] << 8;
        v = (v >> (bit % 8)) & 127;
        if (!esc && v == 27) {
            esc = 1;
            continue;
        }
        out += utf8_char(out, gsm_char(v, esc));
        esc = 0;
    }
    *out = 0;
}
static int unhex(const char *s, uint8_t *p, int max) {
    int n = strlen(s);
    if (!n || n % 2 || n > max * 2 || strspn(s, "0123456789abcdefABCDEF") != (size_t)n)
        return -1;
    for (int i = 0; i < n; i += 2) {
        char b[3] = {s[i], s[i + 1], 0};
        p[i / 2] = strtoul(b, NULL, 16);
    }
    return n / 2;
}
struct incoming {
    char who[96], when[28], body[512];
    unsigned part, total, ref, ref_bits, dcs;
};
static unsigned decimal8(unsigned v) { return (v & 15) * 10 + (v >> 4); }
static int decode_sms(const char *hex, struct incoming *msg) {
    uint8_t data[320];
    int n = unhex(hex, data, sizeof data);
    if (n < 15)
        return -1;
    int i = 1 + data[0];
    if (i + 3 > n)
        return -1;
    int flags = data[i++], len = data[i++], type = data[i++], bytes = (len + 1) / 2;
    if (flags & 3 || len > 24 || i + bytes + 10 > n)
        return -1;
    memset(msg, 0, sizeof *msg);
    if ((type & 0x70) == 0x50)
        unpack7(msg->who, data + i, bytes, 0, len * 4 / 7);
    else {
        char *t = msg->who;
        if ((type & 0x70) == 0x10)
            *t++ = '+';
        for (int j = 0; j < len; j++) {
            int v = (data[i + j / 2] >> ((j % 2) * 4)) & 15;
            *t++ = v < 10 ? '0' + v : '?';
        }
    }
    i += bytes + 1;
    int dcs = data[i++];
    msg->dcs = dcs;
    snprintf(msg->when, sizeof msg->when, "%02u.%02u.%02u %02u:%02u", decimal8(data[i + 2]),
             decimal8(data[i + 1]), decimal8(data[i]), decimal8(data[i + 3]),
             decimal8(data[i + 4]));
    i += 7;
    int udl = data[i++], alpha = (dcs >> 2) & 3;
    if ((dcs & 240) == 224)
        alpha = 2;
    int octets = alpha ? udl : (udl * 7 + 7) / 8;
    if (octets > 140 || i + octets > n)
        return -1;
    uint8_t *p = data + i;
    int h = 0;
    if (flags & 64) {
        if (!octets)
            return -1;
        h = 1 + p[0];
        if (h > octets)
            return -1;
        for (int j = 1; j + 2 <= h;) {
            int id = p[j++], l = p[j++];
            if (j + l > h)
                return -1;
            if ((id == 0 && l == 3) || (id == 8 && l == 4)) {
                msg->ref_bits = l == 3 ? 8 : 16;
                msg->ref = l == 3 ? p[j] : (p[j] << 8) | p[j + 1];
                msg->total = p[j + l - 2];
                msg->part = p[j + l - 1];
                if (!msg->part || msg->part > msg->total)
                    return -1;
            }
            j += l;
        }
    }
    if (alpha == 0)
        unpack7(msg->body, p, octets, (h * 8 + 6) / 7, udl);
    else if (alpha == 2) {
        if ((octets - h) % 2)
            return -1;
        char *t = msg->body;
        for (int j = h; j + 1 < octets; j += 2)
            t += utf8_char(t, p[j] * 256 + p[j + 1]);
    } else
        return -1;
    return 0;
}
#ifndef INBOX_PATH
#define INBOX_PATH "/run/phone/.sms"
#endif
static int store_received(const char *hex) {
    struct incoming msg;
    if (decode_sms(hex, &msg))
        return -1;
    mkdir(INBOX_PATH, 0700);
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    char dest[256];
    snprintf(dest, sizeof dest, INBOX_PATH "/%012lld-%09ld.txt", (long long)ts.tv_sec, ts.tv_nsec);
    FILE *f = fopen(INBOX_PATH "/.new", "w");
    if (!f)
        return -1;
    fprintf(f, "%s\n%s", msg.who, msg.when);
    if (msg.total > 1)
        fprintf(f, "  (%u/%u) #%08X", msg.part, msg.total,
                (msg.ref_bits << 24) | (msg.dcs << 16) | msg.ref);
    fprintf(f, "\n%s\n", msg.body);
    int err = fflush(f) || ferror(f) || fsync(fileno(f));
    if (fclose(f) || err)
        return -1;
    if (rename(INBOX_PATH "/.new", dest))
        return -1;
    // Keep the first unread delivery across reboots. Appending a filename
    // also changes mtime for each late segment without storing SMS text.
    f = fopen(INBOX_PATH "/.unread", "a");
    if (f) {
        fprintf(f, "%s\n", strrchr(dest, '/') + 1);
        fclose(f);
    }
    return 0;
}
