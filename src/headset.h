#include "../audio/jack.h"
static int wired_headphones;
static int64_t headset_tap;

static void headset_icon(int x) {
    if (!wired_headphones)
        return;
    box(x + 4, 4, 6, 2, WHITE, 255);
    box(x + 2, 5, 2, 2, WHITE, 255);
    box(x + 10, 5, 2, 2, WHITE, 255);
    box(x + 1, 7, 2, 6, WHITE, 255);
    box(x + 11, 7, 2, 6, WHITE, 255);
    box(x, 11, 4, 6, WHITE, 255);
    box(x + 10, 11, 4, 6, WHITE, 255);
}

static int headset_input(void) {
    for (int i = 0; i < 32; i++) {
        char file[64], name[64] = {0};
        snprintf(file, sizeof file, "/dev/input/event%d", i);
        int fd = open(file, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
        if (fd < 0)
            continue;
        if (ioctl(fd, EVIOCGNAME(sizeof name - 1), name) > 0 && !strcmp(name, "ACCDET"))
            return fd;
        close(fd);
    }
    return -1;
}

static char headset_key(int code, int64_t t) {
    switch (code) {
    case KEY_PLAYPAUSE:
        if (headset_tap && t <= headset_tap) {
            headset_tap = 0;
            return '#';
        }
        headset_tap = t + 350;
        return 0;
    case KEY_VOLUMEUP:
        return 'U';
    case KEY_VOLUMEDOWN:
        return 'D';
    case KEY_NEXTSONG:
        return '#';
    case KEY_PREVIOUSSONG:
        return '*';
    }
    return 0;
}
