#include "port.h"
int main(void) {
    int fd = open("/dev/ttyC0", O_RDWR | O_NONBLOCK);
    if (fd < 0)
        return 1;
    char b[4096];
    const char *tests[] = {
        "AT+CMGF=?\r",   "AT+CPMS=?\r", "AT+CNMI=?\r", "AT+CSCS=?\r",   "AT+CGATT?\r",
        "AT+CGREG?\r",   "AT+CEREG?\r", "AT+CLCC=?\r", "AT+COPS=3,0\r", "AT+COPS?\r",
        "AT+COPS=3,2\r", "AT+COPS?\r",  NULL};
    for (int i = 0; tests[i]; i++) {
        int r = at(fd, tests[i], b, sizeof b, 2500);
        printf("%.*s rc=%d\n", (int)strlen(tests[i]) - 1, tests[i], r);
        char *save, *s = strtok_r(b, "\r\n", &save);
        while (s) {
            if (!strncmp(s, "+COPS:", 6) || !strncmp(s, "+CMGF:", 6) || !strncmp(s, "+CPMS:", 6) ||
                !strncmp(s, "+CNMI:", 6) || !strncmp(s, "+CSCS:", 6) || !strncmp(s, "+CGATT:", 7) ||
                !strncmp(s, "+CGREG:", 7) || !strncmp(s, "+CEREG:", 7))
                puts(s);
            s = strtok_r(NULL, "\r\n", &save);
        }
    }
    return 0;
}
