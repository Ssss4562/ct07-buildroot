#pragma once
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "text-copy.h"

struct vcard {
    char name[80], number[36];
};

static void vcard_write(FILE *f, const char *name, const char *number) {
    fputs("BEGIN:VCARD\r\nVERSION:3.0\r\nFN:", f);
    for (const char *p = name; *p; p++) {
        if (strchr(",;\\", *p))
            fputc('\\', f);
        if ((unsigned char)*p >= 32)
            fputc(*p, f);
    }
    fprintf(f, "\r\nTEL;TYPE=CELL:%s\r\nEND:VCARD\r\n", number);
}

// Read a complete physical line. Never treat a suffix of an oversized field
// as another property. Unsupported fields are skipped.
static int vcard_line(FILE *f, char *line, size_t capacity) {
    size_t n = 0;
    int bad = 0, c;
    while ((c = getc(f)) != EOF && c != '\n') {
        if (!c || n + 1 >= capacity)
            bad = 1;
        else
            line[n++] = c;
    }
    if (n && line[n - 1] == '\r')
        n--;
    line[bad ? 0 : n] = 0;
    return c != EOF || n != 0;
}

static int vcard_next(FILE *f, struct vcard *card) {
    char line[512];
    int inside = 0;
    while (vcard_line(f, line, sizeof line)) {
        if (!strcasecmp(line, "BEGIN:VCARD")) {
            *card = (struct vcard){0};
            inside = 1;
            continue;
        }
        if (!inside)
            continue;
        if (!strcasecmp(line, "END:VCARD"))
            return 1;
        char *value = strchr(line, ':');
        if (!value)
            continue;
        *value++ = 0;
        line[strcspn(line, ";")] = 0;
        if (!strcasecmp(line, "FN")) {
            char *to = value;
            for (char *p = value; *p; p++) {
                if (*p == '\\' && p[1])
                    p++;
                if ((unsigned char)*p >= 32)
                    *to++ = *p;
            }
            *to = 0;
            copy_text(card->name, sizeof card->name, value);
        } else if (!strcasecmp(line, "TEL") && !*card->number) {
            if (!strncasecmp(value, "tel:", 4))
                value += 4;
            size_t n = 0;
            for (; *value; value++) {
                if (strchr(" ()-.", *value))
                    continue;
                if (n + 1 >= sizeof card->number)
                    break;
                if ((*value >= '0' && *value <= '9') || (!n && *value == '+'))
                    card->number[n++] = *value;
                else
                    break;
            }
            card->number[*value || n < 3 ? 0 : n] = 0;
        }
    }
    return 0;
}
