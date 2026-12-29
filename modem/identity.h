#pragma once
#include <string.h>

struct identity {
    char imei[2][16];
};

static inline int valid_imei(const char *s) {
    return s[15] == 0 && strspn(s, "0123456789") == 15 && strspn(s, "0") != 15;
}

// Accept an isolated 15-digit CGSN result. Ignore AT echo, other URCs and errors.
static inline int parse_cgsn(char *reply, char out[16]) {
    char *line;
    while ((line = strsep(&reply, "\r\n"))) {
        line += strspn(line, " \t");
        if (!strncmp(line, "+CGSN:", 6) || !strncmp(line, "+CGSN=", 6)) {
            line += 6;
            line += strspn(line, " \t");
        }
        int quote = *line == '"';
        line += quote;
        if (strspn(line, "0123456789") != 15 || (quote && line[15] != '"'))
            continue;
        char *end = line + 15 + quote;
        if (end[strspn(end, " \t")] || strspn(line, "0") == 15)
            continue;
        memcpy(out, line, 15);
        out[15] = 0;
        return 1;
    }
    return 0;
}
