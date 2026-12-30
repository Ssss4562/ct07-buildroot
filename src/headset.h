#include "../audio/jack.h"
#include "../modem/control.h"
static int wired_headphones;
static int64_t headset_tap, headset_down;
static int headset_second, headset_context;

static void headset_reset(void) { headset_tap = headset_down = headset_second = 0; }

static const char *capture_pcm(void) {
    return jack_type() == JACK_HEADSET ? "ct07_hs_mic" : "default";
}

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
    if (wired_headphones == JACK_HEADSET) {
        box(x + 6, 16, 5, 1, WHITE, 255);
        box(x + 5, 15, 3, 3, WHITE, 255);
    }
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

// Some remotes report the same KEY_PLAYPAUSE and ADC level for all three buttons.
// A release must match a press in the same context before it can affect a call.
static char headset_key(int code, int value, int64_t t, int call) {
    if (headset_context != call) {
        headset_reset();
        headset_context = call;
    }
    if (value != 0 && value != 1)
        return 0;
    if (code != KEY_PLAYPAUSE) {
        if (!value || (call && call != ACTIVE))
            return 0;
        if (code == KEY_VOLUMEUP)
            return 'U';
        if (code == KEY_VOLUMEDOWN)
            return 'D';
        if (!call && code == KEY_NEXTSONG)
            return '#';
        if (!call && code == KEY_PREVIOUSSONG)
            return '*';
        return 0;
    }
    if (value) {
        headset_down = t;
        headset_second = headset_tap && t <= headset_tap;
        headset_tap = 0;
        return 0;
    }
    if (!headset_down)
        return 0;
    int64_t duration = t - headset_down;
    headset_down = 0;
    if (duration < 0 || duration > 10000)
        return 0;
    if (call) {
        if (duration >= 700) {
            if (call == INCOMING)
                return 'g';
            if (call == ACTIVE || call == HELD || call == DIALING || call == ALERTING)
                return 'e';
        }
        if (call != ACTIVE)
            return 0;
    } else if (duration >= 550) {
        return headset_second ? 'D' : 'U';
    }
    if (headset_second)
        return call ? 'D' : '#';
    headset_tap = t + 350;
    return 0;
}

static char headset_timeout(int64_t t, int call) {
    if (headset_context != call)
        headset_reset();
    if (!headset_tap || t <= headset_tap)
        return 0;
    headset_tap = 0;
    return call == ACTIVE ? 'U' : 'o';
}
