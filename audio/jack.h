#pragma once
#include <fcntl.h>
#include <unistd.h>

// MediaTek ACCDET reports 1 with a microphone, 2 without one.
static int jack_connected(void) {
    char value;
    int fd = open("/sys/class/switch/h2w/state", O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return -1;
    int n = read(fd, &value, 1);
    close(fd);
    if (n != 1)
        return -1;
    return value == '1' || value == '2';
}
