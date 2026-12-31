// The notification must never replace the inbox used by an open reader,
// reply or delete dialog. Keep only a short preview and a stable file ID.
static struct {
    int count, hidden;
    char anchor[27], sender[96], time[6], preview[320];
} sms_notice;
static int sms_visible(void) {
    return unread && sms_notice.count && !sms_notice.hidden;
}
static int mail_contains(const struct mail_group *g, const char *file) {
    if (!*file) return 0;
    for (unsigned i = 0; i < g->total; i++)
        if (!strcmp(g->file[i], file)) return 1;
    return 0;
}
static int sms_update_notice(void) {
    struct mail_group *groups = calloc(60, sizeof *groups);
    if (!groups) return 0;
    int count = mail_load(groups);
    if (!count) {
        free(groups);
        return 0;
    }
    FILE *marker = fopen(INBOX_PATH "/.unread", "r");
    char id[64], latest[27] = "";
    int seen[60] = {0}, total = 0, index = 0;
    if (marker) {
        while (fgets(id, sizeof id, marker)) {
            id[strcspn(id, "\r\n")] = 0;
            if (strlen(id) != 26) continue;
            for (int i = 0; i < count; i++) {
                if (!mail_contains(&groups[i], id)) continue;
                if (!seen[i]++) total++;
                index = i;
                copy_text(latest, sizeof latest, id);
                break;
            }
        }
        fclose(marker);
    }
    struct mail_group *g = &groups[index];
    int same = mail_contains(g, sms_notice.anchor);
    if (!same) sms_notice.hidden = 0;
    sms_notice.count = total ? total : 1; // Older firmware used an empty marker.
    if (!*latest)
        for (unsigned i = 0; i < g->total; i++)
            if (strcmp(g->file[i], latest) > 0) copy_text(latest, sizeof latest, g->file[i]);
    copy_text(sms_notice.anchor, sizeof sms_notice.anchor, latest);
    copy_text(sms_notice.sender, sizeof sms_notice.sender, g->from);
    snprintf(sms_notice.time, sizeof sms_notice.time, "%.5s", strlen(g->stamp) == 14 ? g->stamp + 9 : "");
    char *body = mail_body(g);
    if (!body || !*g->file[0])
        snprintf(sms_notice.preview, sizeof sms_notice.preview, tr("Получено частей: %u из %u"),
                 g->received, g->total);
    else {
        size_t n = strcspn(body, "\r\n");
        if (n >= sizeof sms_notice.preview) {
            n = sizeof sms_notice.preview - 1;
            while ((body[n] & 0xc0) == 0x80) n--;
        }
        memcpy(sms_notice.preview, body, n);
        sms_notice.preview[n] = 0;
    }
    free(body);
    free(groups);
    return !same;
}
static void sms_notice_draw(void) {
    int locked = page == LOCK;
    int y = locked ? 133 : SE ? 96 : 130;
    int h = locked ? 49 : 103;
    unsigned accent = SE ? 0xa6e7ff : 0x9cf1cd;
    for (int j = 0; j < h; j++) {
        int inset = j < 2 || j >= h - 2 ? 4 : j < 4 || j >= h - 4 ? 1 : 0;
        box(7 + inset, y + j, 226 - 2 * inset, 1, mix(0x1a405c, 0x030d1b, 235*j/h), 242);
    }
    box(12, y, 216, 1, accent, 195);
    icon(0, 33, y + 24, 28);
    char label[56];
    if (sms_notice.count == 1)
        copy_text(label, sizeof label, tr("Новая SMS"));
    else
        snprintf(label, sizeof label, tr("Новых SMS: %d"), sms_notice.count);
    if (locked) {
        text(58, y + 30, 1, WHITE, label);
        return;
    }
    text(56, y + 19, 0, accent, label);
    right(221, y + 19, 0, WHITE, sms_notice.time);
    compact_title(56, y + 42, 164, 1, WHITE, contact_name(sms_notice.sender));
    box(18, y + 51, 204, 1, WHITE, 52);
    const char *s = sms_notice.preview, *p = s, *space = NULL;
    int pixels = 0;
    while (*p) {
        const char *next = p;
        pixels += glyph(0, &next)->advance;
        if (*p == ' ') space = p;
        if (pixels > 204) {
            if (space && space > s) p = space;
            break;
        }
        p = next;
    }
    char first[sizeof sms_notice.preview];
    memcpy(first, s, p - s);
    first[p - s] = 0;
    text(18, y + 72, 0, WHITE, first);
    while (*p == ' ') p++;
    if (*p) compact_title(18, y + 92, 204, 0, WHITE, p);
}
