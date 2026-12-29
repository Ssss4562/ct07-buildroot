#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <time.h>
#include <string.h>
#include <stdlib.h>
static int readfile(const char *path, char *out, int n) {
    int fd = open(path, O_RDONLY);
    if (fd < 0)
        return -1;
    int len = read(fd, out, n - 1);
    close(fd);
    if (len <= 0)
        return -1;
    out[len] = 0;
    return 0;
}
static int getpower(const char *p) {
    char s[32];
    return !readfile(p, s, sizeof s) && *s == 'e';
}
static long usec(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000 + t.tv_nsec / 1000;
}
int main(int argc, char **argv) {
    if (argc != 2 || access("/etc/ct07-buildroot", F_OK))
        return 1;
    int pid = fork();
    if (pid < 0)
        return 1;
    if (!pid) {
        usleep(3000);
        execl("/usr/bin/seninf", "seninf", argv[1], (char *)0);
        _exit(3);
    }
    char pins[4097], prev[128] = "";
    long begin = usec();
    for (int i = 0; i < 130; i++) {
        char line[128];
        if (readfile("/sys/devices/virtual/misc/mtgpio/pin", pins, sizeof pins))
            break;
        char *a = strstr(pins, " 42:"), *b = strstr(pins, " 43:"), *c = strstr(pins, " 91:"),
             *d = strstr(pins, " 92:");
        char *clockpin = strstr(pins, " 45:");
        if (!a || !b || !c || !d || !clockpin || strlen(a) < 8 || strlen(b) < 8 || strlen(c) < 8 ||
            strlen(d) < 8 || strlen(clockpin) < 5)
            break;
        snprintf(line, sizeof line, "IO=%d A=%d RST/PWDN main=%c%c sub=%c%c CLK=%c",
                 getpower("/sys/class/regulator/regulator.15/state"),
                 getpower("/sys/class/regulator/regulator.3/state"), a[7], c[7], b[7], d[7],
                 clockpin[4]);
        if (strcmp(line, prev)) {
            printf("%ldus %s\n", usec() - begin, line);
            strcpy(prev, line);
        }
        usleep(400);
    }
    int status;
    return waitpid(pid, &status, 0) == pid && WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}
