#pragma once
#include <string.h>
static inline int emergency_number(const char *s) {
    return !strcmp(s,"112") || !strcmp(s,"101") || !strcmp(s,"102") ||
           !strcmp(s,"103") || !strcmp(s,"104");
}
// Local service numbers may be short. Keep the international and SMS limits separate.
static inline int voice_number(const char *s) {
    int international = *s=='+';
    s += international;
    size_t n = strlen(s);
    return n >= (international ? 7u : 3u) && n <= 15 && strspn(s,"0123456789")==n;
}
#define CONTROL_PATH "/run/ct07-control"
struct operation {
    int64_t expiry;
    char action, number[17];
    unsigned char slot;
};
enum { IDLE = 0, ACTIVE = 1, HELD = 2, DIALING = 3, ALERTING = 4, INCOMING = 5, WAITING = 6 };
