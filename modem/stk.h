#pragma once
#include "inbox.h"
// ETSI TS 102 223. Decode SET UP MENU, SELECT ITEM and DISPLAY TEXT only.
struct toolkit {
    unsigned char seq, type, qual, id[32];
    int n;
    char title[256], item[32][160];
};
static struct toolkit root_menu, current;
static int tlv_len(const uint8_t *p, int n, int *i) {
    if (*i >= n)
        return -1;
    int l = p[(*i)++];
    if (l == 129 && *i < n)
        l = p[(*i)++];
    else if (l == 130 && *i + 1 < n) {
        l = 256 * p[*i] + p[*i + 1];
        *i += 2;
    } else if (l >= 128)
        return -1;
    return l <= n - *i ? l : -1;
}
static void sim_string(char *s, int size, uint8_t *p, int n, int ucs) {
    if (n && p[0] == 128) {
        ucs = 1;
        n--;
        p++;
    }
    while (n > 0 && size >= 4) {
        unsigned v;
        if (ucs) {
            if (n < 2)
                break;
            v = p[0] * 256 + p[1];
            p += 2;
            n -= 2;
        } else {
            v = gsm_char(*p++, 0);
            n--;
        }
        if (v == 65535)
            break;
        int l = utf8_char(s, v);
        size -= l;
        s += l;
    }
    *s = 0;
}
static int stk_parse(const char *hex, struct toolkit *m) {
    uint8_t b[1024];
    int n = unhex(hex, b, sizeof b), i = 0;
    if (n < 5)
        return -1;
    memset(m, 0, sizeof *m);
    if (b[0] == 208) {
        i = 1;
        int l = tlv_len(b, n, &i);
        if (l < 0)
            return -1;
        n = i + l;
    }
    while (i < n) {
        int tag = b[i++] & 127, l = tlv_len(b, n, &i);
        if (l < 0)
            return -1;
        uint8_t *p = b + i;
        i += l;
        if (tag == 1 && l == 3) {
            m->seq = p[0];
            m->type = p[1];
            m->qual = p[2];
        }
        if (tag == 5)
            sim_string(m->title, sizeof m->title, p, l, 0);
        if (tag == 13 && l > 1)
            sim_string(m->title, sizeof m->title, p + 1, l - 1, (p[0] & 12) == 8);
        if (tag == 15 && l >= 2 && m->n < 32) {
            m->id[m->n] = *p;
            sim_string(m->item[m->n], sizeof m->item[0], p + 1, l - 1, 0);
            m->n++;
        }
    }
    return m->type ? 0 : -1;
}
static void stk_publish(void) {
    FILE *f = fopen("/run/toolkit.new", "w");
    if (!f)
        return;
    fprintf(f, "%d\n%s\n", current.type, current.title);
    for (int j = 0; j < current.n; j++)
        fprintf(f, "%u %s\n", current.id[j], current.item[j]);
    fclose(f);
    rename("/run/toolkit.new", "/run/toolkit");
}
static int terminal(int fd, struct toolkit *m, int code, int id) {
    char cmd[112], b[2048], selection[10] = "";
    if (id >= 0)
        snprintf(selection, sizeof selection, "9001%02X", (unsigned char)id);
    snprintf(cmd, sizeof cmd, "AT+STKTR=\"8103%02X%02X%02X820282818301%02X%s\"\r", m->seq, m->type,
             m->qual, code, selection);
    return at(fd, cmd, b, sizeof b, 2500);
}
static void stk_event(int fd) {
    struct toolkit m;
    int rc = stk_parse(proactive, &m);
    *proactive = 0;
    if (rc)
        return;
    if (m.type == 0x25) {
        root_menu = current = m;
        terminal(fd, &m, 0, -1);
    } else if (m.type == 0x24 || m.type == 0x21)
        current = m;
    else {
        terminal(fd, &m, 0x30, -1);
        return;
    }
    stk_publish();
}
static void stk_action(int fd, int id) {
    if (id < 0) {
        if (current.type == 0x24 || current.type == 0x21)
            terminal(fd, &current, current.type == 0x21 ? 0 : 0x11, -1);
    } else {
        int found = 0;
        for (int j = 0; j < current.n; j++)
            if (current.id[j] == id)
                found = 1;
        if (!found)
            return;
        if (current.type == 0x25) {
            char b[2048], cmd[64];
            snprintf(cmd, sizeof cmd, "AT+STKENV=\"D307820201819001%02X\"\r", id);
            at(fd, cmd, b, sizeof b, 2500);
        } else if (current.type == 0x24)
            terminal(fd, &current, 0, id);
    }
    current = root_menu;
    stk_publish();
}
