#include "inbox.h"
#include "receive-ack.h"
struct voice_event {
    int offer_id, offer_seq;
    int64_t ringing;
    char event_number[20];
};
static struct voice_event voice_events[2];
static int secondary_cmd = -1, secondary_noti = -1;
static int slot_index(int fd) {
    return fd >= 0 && (fd == secondary_cmd || fd == secondary_noti);
}
static int voice_pending(void) {
    return voice_events[0].offer_id || voice_events[1].offer_id ||
           voice_events[0].ringing > monotonic_ms() || voice_events[1].ringing > monotonic_ms();
}
struct event_stream {
    int fd, expect_pdu, overflow;
    char line[2300];
    unsigned used;
};
static struct event_stream streams[6];
// MTK offers the call before RING. Do not treat EAIC mode queries as calls.
static int parse_offer(struct voice_event *v, const char *s) {
    char line[256];
    if (strlen(s) >= sizeof line)
        return 0;
    strcpy(line, s);
    char *rest = line;
    long id = 0, seq = 0;
    for (int i = 0; i < 5; i++) {
        char *field = strsep(&rest, ",");
        if (!field)
            return 0;
        if (i == 1)
            continue; // Caller may be withheld. CLIP/CLCC provides the display number.
        while (*field == ' ')
            field++;
        int quoted = *field == '"';
        field += quoted;
        if (*field < '0' || *field > '9')
            return 0;
        char *end;
        long value = strtol(field, &end, 10);
        if (quoted && *end++ != '"')
            return 0;
        while (*end == ' ')
            end++;
        if (*end || value < 0 || value > 2147483647L)
            return 0;
        if (i == 0)
            id = value;
        if (i == 4)
            seq = value;
    }
    if (!id || id > 255)
        return 0;
    v->offer_id = id;
    v->offer_seq = seq;
    return 1;
}
// A single read can contain several +CMTI notifications.
static unsigned short sms_slots[512];
static unsigned slot_head, slot_count;
static void enqueue_sms(int idx) {
    for (unsigned i = 0; i < slot_count; i++)
        if (sms_slots[(slot_head + i) % 512] == idx) return;
    sms_slots[(slot_head + slot_count++) % 512] = idx;
}
static int next_sms_slot(void) {
    if (!slot_count) return -1;
    int idx = sms_slots[slot_head];
    slot_head = (slot_head + 1) % 512;
    slot_count--;
    return idx;
}

static char proactive[2049];
static void event_line(struct event_stream *st, char *s) {
    while (*s == ' ')
        s++;
    const char *tag = NULL;
    int slot = slot_index(st->fd);
    struct voice_event *v = &voice_events[slot];
    // Messages, USSD and SIM toolkit still belong to the primary SIM.
    if (slot && strncmp(s, "+ECPI:", 6) && strncmp(s, "+EAIC:", 6) &&
        strncmp(s, "+CRING:", 7) && strncmp(s, "+CLIP:", 6) &&
        strcmp(s, "RING") && strcmp(s, "NO CARRIER") && strcmp(s, "BUSY"))
        return;
    if (!strncmp(s, "+CMT:", 5) || !strncmp(s, "+EIMSCMT:", 9)) {
        st->expect_pdu = s[1] == 'E' ? 2 : 1;
        return;
    }
    if (!strncmp(s, "+CMTI:", 6)) {
        int idx;
        if (sscanf(s, "+CMTI: \"SM\", %d", &idx) == 1 && idx > 0 && idx < 512)
            enqueue_sms(idx);
        return;
    }
    if (st->expect_pdu && strlen(s) >= 20 && strspn(s, "0123456789abcdefABCDEF") == strlen(s)) {
        queue_delivery_ack(store_received(s) == 0, st->expect_pdu == 2);
        st->expect_pdu = 0;
        return;
    }
    if (!strcmp(s, "RING") || !strncmp(s, "+CRING:", 7) || !strncmp(s, "+CLIP:", 6)) {
        tag = "ring";
        v->ringing = monotonic_ms() + 6800;
        if (!strncmp(s, "+CLIP:", 6))
            sscanf(s, "+CLIP: \"%17[+0123456789]", v->event_number);
    } else if (!strncmp(s, "+ECPI:", 6)) {
        int id, code;
        if (sscanf(s, "+ECPI: %d, %d", &id, &code) == 2) {
            fprintf(stderr, "ECPI event %d\n", code);
            if (code == 0)
                v->ringing = monotonic_ms() + 6800;
            if (code == 6 || code == 129 || code == 133) {
                v->ringing = 0;
                *v->event_number = 0;
            }
        }
    } else if (!strncmp(s, "+EAIC:", 6) && parse_offer(v, s + 6)) {
        tag = "incoming indication";
    } else if (!strcmp(s, "NO CARRIER") || !strcmp(s, "BUSY")) {
        tag = "release";
        v->offer_id = 0;
        v->ringing = 0;
        *v->event_number = 0;
    } else if (!strncmp(s, "+STKPCI:", 8)) {
        int type = -1;
        if (sscanf(s, "+STKPCI: %d", &type) == 1) {
            fprintf(stderr, "SIM toolkit event %d\n", type);
            if (type == 0)
                sscanf(s, "+STKPCI: 0, \"%2048[0-9A-Fa-f]", proactive);
        }
    } else if (!strncmp(s, "+CUSD:", 6)) {
        ussd_result(s);
    }
    if (tag)
        fprintf(stderr, "MD1 %s\n", tag);
}
static void events(int fd, const char *p, int n) {
    struct event_stream *st = NULL;
    for (unsigned i = 0; i < sizeof streams / sizeof streams[0]; i++) {
        if (streams[i].fd == fd || !streams[i].fd) {
            st = &streams[i];
            st->fd = fd;
            break;
        }
    }
    if (!st)
        return;
    while (n-- > 0) {
        char c = *p++;
        if (c == '\r' || c == '\n') {
            if (st->used && !st->overflow) {
                st->line[st->used] = 0;
                event_line(st, st->line);
            }
            st->used = st->overflow = 0;
        } else if (st->used < sizeof st->line - 1)
            st->line[st->used++] = c;
        else
            st->overflow = 1;
    }
}
