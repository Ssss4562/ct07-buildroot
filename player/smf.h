// Standard MIDI Files, format 0 and synchronous format 1 with PPQN timing.
#pragma once
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

enum { MIDI_LIMIT = 200000, MIDI_BYTES = 4 << 20 };
struct midi_event {
    uint32_t time, order, tempo;
    uint8_t status, a, b;
};
struct midi_song {
    struct midi_event *events;
    unsigned count, length;
};
static unsigned be16(const uint8_t *p) { return p[0] * 256u + p[1]; }
static unsigned be32(const uint8_t *p) { return be16(p) * 65536u + be16(p + 2); }
static int varlen(const uint8_t **p, const uint8_t *end) {
    int value = 0;
    for (int i = 0; i < 4 && *p < end; i++) {
        unsigned b = *(*p)++;
        value = (value << 7) | (b & 127);
        if (!(b & 128))
            return value;
    }
    return -1;
}
static int midi_track(struct midi_song *s, const uint8_t *p, const uint8_t *end) {
    unsigned tick = 0, running = 0;
    while (p < end && s->count < MIDI_LIMIT) {
        int delta = varlen(&p, end);
        if (delta < 0 || p == end || UINT32_MAX - tick < (unsigned)delta)
            return 0;
        tick += delta;
        unsigned status = running;
        if (*p >= 128)
            status = *p++;
        if (!status)
            return 0;
        struct midi_event e = {.time = tick, .order = s->count};
        if (status >= 0xf0) {
            if (status != 0xff && status != 0xf0 && status != 0xf7)
                return 0;
            running = 0;
            if (p == end)
                return 0;
            int meta = status == 0xff ? *p++ : -1;
            int n = varlen(&p, end);
            if (n < 0 || n > end - p)
                return 0;
            if (meta == 0x2f) {
                if (n)
                    return 0;
                s->events[s->count++] = e;
                return 1;
            }
            if (meta == 0x51) {
                if (n != 3 || !(e.tempo = be16(p) * 256u + p[2]))
                    return 0;
                s->events[s->count++] = e;
            }
            p += n;
        } else {
            e.status = running = status;
            if (p == end || (e.a = *p++) >= 128)
                return 0;
            if ((status & 0xe0) != 0xc0 && (p == end || (e.b = *p++) >= 128))
                return 0;
            s->events[s->count++] = e;
        }
    }
    return 0;
}
static int midi_order(const void *l, const void *r) {
    const struct midi_event *a = l, *b = r;
    if (a->time != b->time)
        return a->time < b->time ? -1 : 1;
    return (int)a->order - (int)b->order;
}
static int midi_parse(struct midi_song *s, const uint8_t *data, size_t size) {
    if (size < 14 || size > MIDI_BYTES || memcmp(data, "MThd", 4))
        return 0;
    unsigned head = be32(data + 4), format = be16(data + 8), tracks = be16(data + 10),
             ppqn = be16(data + 12);
    if (head < 6 || head > size - 8 || format > 1 || (!format && tracks != 1) || !tracks ||
        tracks > 256 || !ppqn || ppqn >= 32768)
        return 0;
    const uint8_t *p = data + 8 + head, *end = data + size;
    s->events = calloc(size / 3 < MIDI_LIMIT ? size / 3 : MIDI_LIMIT, sizeof *s->events);
    if (!s->events)
        return 0;
    for (unsigned i = 0; i < tracks; i++) {
        if (end - p < 8 || memcmp(p, "MTrk", 4))
            return 0;
        unsigned n = be32(p + 4);
        p += 8;
        if (n > end - p || !midi_track(s, p, p + n))
            return 0;
        p += n;
    }
    qsort(s->events, s->count, sizeof *s->events, midi_order);
    uint64_t units = 0;
    unsigned tempo = 500000, prev = 0;
    for (unsigned i = 0; i < s->count; i++) {
        struct midi_event *e = s->events + i;
        units += (uint64_t)(e->time - prev) * tempo;
        prev = e->time;
        if (e->tempo)
            tempo = e->tempo;
        uint64_t ms = units / (ppqn * 1000u);
        if (ms > 4 * 3600000)
            return 0;
        e->time = ms;
    }
    s->length = s->events[s->count - 1].time;
    return s->length > 0;
}
