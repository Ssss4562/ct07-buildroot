#pragma once
#define CONTROL_PATH "/run/ct07-control"
struct operation {
    int64_t expiry;
    char action, number[17];
    unsigned char slot;
};
enum { IDLE = 0, ACTIVE = 1, HELD = 2, DIALING = 3, ALERTING = 4, INCOMING = 5, WAITING = 6 };
