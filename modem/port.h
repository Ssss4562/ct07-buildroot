#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <poll.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <stdint.h>
static int64_t monotonic_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
#ifdef CELL_EVENTS
#include "events.h"
#endif
static int at_response(int fd, const char *cmd, char *response, int len, int timeout, int prompt) {
    int64_t until = monotonic_ms() + timeout;
    int n = 0;
    response[0] = 0;
    if (write(fd, cmd, strlen(cmd)) != (int)strlen(cmd))
        return -1;
    struct pollfd p = {fd, POLLIN, 0};
    for (int i = 0; i < 64 && n < len - 1; i++) {
        int64_t left = until - monotonic_ms();
        if (left <= 0 || poll(&p, 1, left) <= 0)
            return -1;
        int r = read(fd, response + n, len - 1 - n);
        if (r <= 0)
            return -1;
#ifdef CELL_EVENTS
        events(fd, response + n, r);
#endif
        n += r;
        response[n] = 0;
        if (prompt && strchr(response, '>'))
            return 0;
        if (strstr(response, "\r\nOK\r") || strstr(response, "\nOK\n"))
            return prompt ? 1 : 0;
        if (!strncmp(cmd, "AT+CGDATA=", 10) && strstr(response, "CONNECT"))
            return 0;
        if (strstr(response, "ERROR") ||
            ((!strncmp(cmd, "ATD", 3) || !strcmp(cmd, "ATA\r")) &&
             (strstr(response, "NO CARRIER") || strstr(response, "BUSY") ||
              strstr(response, "NO ANSWER"))))
            return 1;
    }
    return -1;
}

#define at(fd, cmd, buf, len, timeout) at_response(fd, cmd, buf, len, timeout, 0)
#define at_prompt(fd, cmd, buf, len, timeout) at_response(fd, cmd, buf, len, timeout, 1)
