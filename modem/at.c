#include "port.h"
int main(void) {
    int fd = open("/dev/ttyC0", O_RDWR | O_NONBLOCK);
    if (fd < 0) {
        perror("ttyC0");
        return 1;
    }
    char b[2048];
    const char *tests[] = {"AT\r",       "AT+CMEE=1\r", "AT+ESIMS?\r", "AT+EFUN?\r",
                           "AT+CFUN?\r", "AT+CPIN?\r",  "AT+CREG?\r",  "AT+CSQ\r"};
    for (int i = 0; i < 8; i++) {
        int r = at(fd, tests[i], b, sizeof b, 1600);
        printf("%d rc=%d\n", i, r);
        char *save, *s = strtok_r(b, "\r\n", &save);
        while (s) {
            if (!strncmp(s, "+ESIMS:", 7) || !strncmp(s, "+EFUN:", 6) || !strncmp(s, "+CPIN:", 6) ||
                !strncmp(s, "+CFUN:", 6) || !strncmp(s, "+CREG:", 6) || !strncmp(s, "+CSQ:", 5) ||
                !strncmp(s, "+CME ERROR:", 11))
                puts(s);
            s = strtok_r(NULL, "\r\n", &save);
        }
        if (r < 0)
            break;
    }
    return 0;
}
