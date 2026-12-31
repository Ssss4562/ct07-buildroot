#pragma once
#include <dirent.h>
#include "text-copy.h"
#include "ui-text.h"
#ifndef INBOX_PATH
#define INBOX_PATH "/run/phone/.sms"
#endif

// Each part stays in its original atomic file. Index messages, not individual
// deliveries, so a late part or a restart never loses the rest of a message.
struct mail_group {
    char from[96], stamp[28], file[255][27];
    long long newest;
    unsigned ref, total, received;
};
static struct mail_group inbox[60];
static int mailcount, opened_mail;
static char mailtitle[60][128];

static int mail_filter(const struct dirent *e) {
    const char *s = e->d_name;
    return strlen(s) == 26 && strspn(s, "0123456789") == 12 && s[12] == '-' &&
           strspn(s + 13, "0123456789") == 9 && !strcmp(s + 22, ".txt");
}
static int mail_order(const struct dirent **a, const struct dirent **b) {
    return strcmp((*b)->d_name, (*a)->d_name);
}
static FILE *mail_open(const char *name, char *from, char *stamp) {
    char path[256];
    snprintf(path, sizeof path, INBOX_PATH "/%.26s", name);
    int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return NULL;
    FILE *f = fdopen(fd, "r");
    if (!f) { close(fd); return NULL; }
    if (!fgets(from, 96, f) || !fgets(stamp, 80, f) || !strchr(stamp, '\n')) {
        fclose(f);
        return NULL;
    }
    from[strcspn(from, "\r\n")] = 0;
    stamp[strcspn(stamp, "\r\n")] = 0;
    return f;
}
static void mail_index(struct mail_group *groups, int *count, const char *name) {
    char from[96], stamp[80];
    FILE *f = mail_open(name, from, stamp);
    if (!f) return;
    fclose(f);
    long long received = strtoll(name, NULL, 10);
    unsigned part = 1, total = 1, ref = 0;
    char *suffix = strstr(stamp, "  (");
    if (suffix && sscanf(suffix, "  (%3u/%3u) #%8x", &part, &total, &ref) >= 2 &&
        part && part <= total && total <= 255)
        *suffix = 0;
    else
        part = total = 1;
    struct mail_group *g = NULL;
    if (total > 1 && *from) {
        for (int i = 0; i < *count; i++) {
            struct mail_group *m = &groups[i];
            if (m->total != total || m->ref != ref || strcmp(m->from, from)) continue;
            // Legacy files lack a UDH reference. Only match the same SMSC
            // minute within a short burst. A repeated index starts a new set.
            if (m->newest - received > (ref ? 86400 : 120) ||
                (!ref && strcmp(m->stamp, stamp))) continue;
            if (!*m->file[part - 1]) g = m;
            break;
        }
    }
    if (!g) {
        if (*count == 60) return;
        g = &groups[(*count)++];
        memset(g, 0, sizeof *g);
        copy_text(g->from, sizeof g->from, from);
        g->total = total;
        g->ref = ref;
        g->newest = received;
    }
    if (!g->received || part == 1)
        snprintf(g->stamp, sizeof g->stamp, "%.27s", stamp);
    copy_text(g->file[part - 1], sizeof g->file[part - 1], name);
    g->received++;
}
static int mail_load(struct mail_group *groups) {
    int count = 0;
    struct dirent **list;
    int n = scandir(INBOX_PATH, &list, mail_filter, mail_order);
    if (n < 0) return 0;
    int done = 0;
    for (int i = 0; i < n; i++) {
        if (!done) mail_index(groups, &count, list[i]->d_name);
        free(list[i]);
        if (!done && count == 60) {
            done = 1;
            for (int j = 0; j < count; j++)
                if (groups[j].received < groups[j].total) done = 0;
        }
    }
    free(list);
    return count;
}
static void mail_list(void) {
    mailcount = mail_load(inbox);
    for (int i = 0; i < mailcount; i++) {
        struct mail_group *g = &inbox[i];
        char progress[24] = "";
        if (g->received < g->total)
            snprintf(progress, sizeof progress, "%u/%u ", g->received, g->total);
        snprintf(mailtitle[i], sizeof mailtitle[i], "%.5s  %.8s%.95s", g->stamp, progress,
                 *g->from ? g->from : "SMS");
    }
}
static char *mail_body(const struct mail_group *g) {
    char *body = malloc(g->total * 513 + 1);
    if (!body) return NULL;
    char *out = body;
    for (unsigned i = 0; i < g->total; i++) {
        if (!*g->file[i]) {
            out += snprintf(out, 100, tr("\n[Нет части %u из %u]\n"), i + 1, g->total);
            continue;
        }
        char from[96], stamp[80];
        FILE *f = mail_open(g->file[i], from, stamp);
        if (!f) { free(body); return NULL; }
        size_t n = fread(out, 1, 513, f);
        int error = ferror(f) || n > 512 || strcmp(from, g->from);
        fclose(f);
        if (error) { free(body); return NULL; }
        // Strip only the record separator written by store_received.
        out += n - (n && out[n - 1] == '\n');
    }
    *out = 0;
    return body;
}
static int mail_delete(const struct mail_group *g) {
    int dir = open(INBOX_PATH, O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    if (dir < 0) return -1;
    int result = 0;
    for (unsigned i = 0; i < g->total; i++)
        if (*g->file[i] && unlinkat(dir, g->file[i], 0)) result = -1;
    close(dir);
    return result;
}
