#pragma once
#include <fcntl.h>
#include <unistd.h>

// MediaTek ACCDET reports 1 with a microphone, 2 without one.
enum { JACK_NONE, JACK_HEADSET, JACK_HEADPHONES };
#define JACK_RELEASED "/run/ct07-jack-released"
static int jack_raw(void) {
    char value;
    int fd = open("/sys/class/switch/h2w/state", O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return -1;
    int n = read(fd, &value, 1);
    close(fd);
    if (n != 1)
        return -1;
    return value >= '0' && value <= '2' ? value - '0' : -1;
}

static int jack_type(void) {
    int type = jack_raw();
    if (type == JACK_HEADPHONES && !access(JACK_RELEASED, F_OK)) return JACK_NONE;
    return type;
}

static inline int jack_connected(void) {
    int type = jack_type();
    return type < 0 ? -1 : type != JACK_NONE;
}
