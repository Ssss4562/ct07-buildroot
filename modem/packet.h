#include <arpa/inet.h>
static int packet;
static void data_status(int value) {
    packet = value;
    FILE *f = fopen("/run/data.new", "w");
    if (f) {
        fprintf(f, "%d\n", value);
        fclose(f);
        rename("/run/data.new", "/run/data");
    }
}
static int address(const char *text) {
    struct in_addr a;
    return inet_pton(AF_INET, text, &a) == 1 && a.s_addr && a.s_addr != INADDR_NONE;
}
static void data_stop(int fd, int result) {
    char b[4096];
    system("/etc/packet down");
    at(fd, "AT+CGACT=0,1\r", b, sizeof b, 8000);
    data_status(result);
}
static void data_start(int fd) {
    char b[8192], ip[16] = "", d1[16] = "", d2[16] = "", *p;
    data_status(2);
    if (at(fd, "AT+CREG?\r", b, sizeof b, 2000) || !(p = strstr(b, "+CREG:")) || !strstr(p, ",1")) {
        data_status(-1);
        return;
    }
    if (at(fd, "AT+COPS?\r", b, sizeof b, 2000) || !strstr(b, "\"25020\"")) {
        data_status(-2);
        return;
    }
    if (at(fd, "AT+CGATT?\r", b, sizeof b, 2000) || !strstr(b, "+CGATT: 1")) {
        at(fd, "AT+EGFB=0,1\r", b, sizeof b, 2000);
        at(fd, "AT+EGTYPE=4\r", b, sizeof b, 3000);
        for (int n = 0; n < 10; n++) {
            sleep(1);
            if (!at(fd, "AT+CGATT?\r", b, sizeof b, 2000) && strstr(b, "+CGATT: 1"))
                break;
        }
        if (!strstr(b, "+CGATT: 1")) {
            data_status(-3);
            return;
        }
    }
    at(fd, "AT+CGPRCO=1,\"\",\"\",\"\",\"\",2,1,1,0,1\r", b, sizeof b, 3000);
    if (at(fd, "AT+CGDCONT=1,\"IP\",\"internet.t2.ru\",,0,0\r", b, sizeof b, 3000)) {
        data_status(-4);
        return;
    }
    at(fd, "AT+CGEREP=1,0\r", b, sizeof b, 2000);
    if (at(fd, "AT+CGACT=1,1\r", b, sizeof b, 30000)) {
        int code = 0;
        if ((p = strstr(b, "+CME ERROR:")))
            sscanf(p, "+CME ERROR: %d", &code);
        data_status(code > 0 ? -code : -5);
        return;
    }
    if (at(fd, "AT+CGPADDR=1\r", b, sizeof b, 2500) || !(p = strstr(b, "+CGPADDR:")) ||
        sscanf(p, "+CGPADDR: 1, \"%15[0-9.]", ip) != 1 || !address(ip)) {
        data_stop(fd, -6);
        return;
    }
    at(fd, "AT+EGLD=1\r", b, sizeof b, 2500);
    if (at(fd, "AT+CGDATA=\"M-CCMNI\",1,1\r", b, sizeof b, 6000)) {
        data_stop(fd, -7);
        return;
    }
    if (!at(fd, "AT+CGPRCO?\r", b, sizeof b, 2000) && (p = strstr(b, "+CGPRCO: 1,")))
        sscanf(p, "+CGPRCO: 1, \"%15[0-9.]\", \"%15[0-9.]", d1, d2);
    if (!address(d1))
        strcpy(d1, "1.1.1.1");
    if (!address(d2))
        strcpy(d2, "8.8.8.8");
    char cmd[96];
    snprintf(cmd, sizeof cmd, "/etc/packet up %s %s %s", ip, d1, d2);
    if (system(cmd)) {
        data_stop(fd, -8);
        return;
    }
    data_status(1);
}
