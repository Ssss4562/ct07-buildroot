#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static inline int ussd_valid(const char *s) {
    size_t n = strlen(s);
    return n >= 3 && n < 17 && s[0] == '*' && s[n - 1] == '#' && strspn(s, "*0123456789") == n - 1;
}
static inline void ussd_cmd(const char *code, char *cmd) {
    strcpy(cmd, "AT+ECUSD=2,1,\"");
    for (; *code; code++)
        snprintf(cmd + strlen(cmd), 5, "%04X", (unsigned char)*code);
    strcat(cmd, "\",72\r");
}
static inline int utf8_char(char *p, unsigned code) {
    if (code < 32 || code == 127 || (code >= 0xd800 && code <= 0xdfff))
        code = ' ';
    if (code < 128) {
        p[0] = code;
        return 1;
    }
    if (code < 2048) {
        p[0] = 192 | (code >> 6);
        p[1] = 128 | (code & 63);
        return 2;
    }
    p[0] = 224 | (code >> 12);
    p[1] = 128 | ((code >> 6) & 63);
    p[2] = 128 | (code & 63);
    return 3;
}
static inline void ussd_store(int status, const char *text) {
    FILE *f = fopen("/run/ussd.new", "w");
    if (!f)
        return;
    fprintf(f, "%d\n%s\n", status, text);
    fclose(f);
    rename("/run/ussd.new", "/run/ussd");
}
static inline void ussd_result(char *s) {
    char hex[1450] = "", text[1450] = "";
    int status = 0, dcs = 0;
    int n = sscanf(s, "+CUSD: %d, \"%1448[^\"]\", %d", &status, hex, &dcs);
    if (n < 1)
        return;
    int len = strlen(hex), used = 0;
    if (len && len % 4 == 0 && strspn(hex, "0123456789abcdefABCDEF") == strlen(hex) &&
        (dcs == 72 || dcs == 8 || !strncmp(hex, "00", 2) || !strncmp(hex, "04", 2))) {
        for (int j = 0; j < len; j += 4) {
            char w[5] = {0};
            memcpy(w, hex + j, 4);
            used += utf8_char(text + used, strtoul(w, NULL, 16));
        }
    } else
        strcpy(text, hex);
    fprintf(stderr, "USSD result %d dcs=%d bytes=%zu\n", status, dcs, strlen(text));
    ussd_store(status, text);
}
