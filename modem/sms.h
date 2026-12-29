#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/un.h>
#define SMS_PATH "/run/ct07-sms"
struct sms_request {
    int64_t expires;
    char number[17], text[400];
};
enum { SMS_ACCEPTED = 'A', SMS_FAILED = 'F', SMS_UNKNOWN = '?', SMS_OFFLINE = 'N' };
static int sms_number(const char *s) {
    if (*s == '+')
        s++;
    size_t n = strlen(s);
    return n >= 7 && n <= 15 && strspn(s, "0123456789") == n;
}
// A single SMS-SUBMIT, default SMSC, no validity period, UCS-2BE.
static int sms_pdu(const char *number, const char *text, char out[330]) {
    if (!sms_number(number) || !*text)
        return -1;
    unsigned char data[164] = {0, 1, 0};
    int i = 3, international = *number == '+';
    number += international;
    data[i++] = strlen(number);
    data[i++] = international ? 0x91 : 0x81;
    while (*number) {
        int lo = *number++ - '0';
        int hi = *number ? *number++ - '0' : 15;
        data[i++] = hi * 16 + lo;
    }
    data[i++] = 0;
    data[i++] = 8;
    int udl = i++;
    const unsigned char *p = (const unsigned char *)text;
    while (*p) {
        unsigned c = *p++;
        if (c >= 0x80) {
            if (c < 0xc2 || c >= 0xf0 || (*p & 0xc0) != 0x80)
                return -1;
            int third = c >= 0xe0;
            c = ((c & (third ? 15 : 31)) << 6) | (*p++ & 63);
            if (third) {
                if ((*p & 0xc0) != 0x80)
                    return -1;
                c = (c << 6) | (*p++ & 63);
                if (c < 0x800 || (c >= 0xd800 && c <= 0xdfff))
                    return -1;
            }
        }
        if (i - udl - 1 >= 140)
            return -1;
        data[i++] = c >> 8;
        data[i++] = c;
    }
    data[udl] = i - udl - 1;
    for (int k = 0; k < i; k++)
        snprintf(out + 2 * k, 3, "%02X", data[k]);
    return i - 1;
}
