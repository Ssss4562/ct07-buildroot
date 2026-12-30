#include "smf.h"
#define TSF_NO_STDIO
#define TSF_IMPLEMENTATION
#include <tsf.h>

static void midi_apply(tsf *s, struct midi_event e) {
    int c = e.status & 15;
    switch (e.status >> 4) {
    case 8:
        tsf_channel_note_off(s, c, e.a);
        break;
    case 9:
        if (e.b)
            tsf_channel_note_on(s, c, e.a, e.b / 127.0f);
        else
            tsf_channel_note_off(s, c, e.a);
        break;
    case 11:
        tsf_channel_midi_control(s, c, e.a, e.b);
        break;
    case 12:
        tsf_channel_set_presetnumber(s, c, e.a, c == 9);
        break;
    case 14:
        tsf_channel_set_pitchwheel(s, c, e.a + (e.b << 7));
        break;
    }
}
static unsigned midi_seek(tsf *s, const struct midi_song *song, unsigned pos) {
    tsf_reset(s);
    // Drain the short release ramp from the previous position.
    int16_t discard[2048];
    tsf_render_short(s, discard, 1024, 0);
    for (int c = 0; c < 16; c++)
        tsf_channel_set_presetnumber(s, c, 0, c == 9);
    unsigned i = 0;
    // Restore controllers, instruments and held notes without rendering the skipped audio.
    uint8_t held[16][128] = {{0}};
    while (i < song->count && song->events[i].time < pos) {
        struct midi_event e = song->events[i++];
        unsigned c = e.status & 15, type = e.status >> 4;
        if (type == 8 || type == 9) {
            held[c][e.a] = type == 9 ? e.b : 0;
        } else {
            if (type == 11 && (e.a == 120 || e.a == 123))
                memset(held[c], 0, sizeof held[c]);
            midi_apply(s, e);
        }
    }
    for (int c = 0; c < 16; c++)
        for (int k = 0; k < 128; k++)
            if (held[c][k]) tsf_channel_note_on(s, c, k, held[c][k] / 127.0f);
    return i;
}
static int midi_stream(tsf *s, const struct midi_song *song) {
    tsf_set_output(s, TSF_STEREO_INTERLEAVED, 48000, -6.0f);
    if (!tsf_set_max_voices(s, 48))
        return 4;
    unsigned i = midi_seek(s, song, 0), pos = 0;
    state.length = song->length;
    origin = ms();
    report(0, 0);
    while (pos < song->length) {
        int action = control((int)pos - 145);
        if (action < 0)
            break;
        if (action > 0) {
            pos = target;
            i = midi_seek(s, song, pos);
            continue;
        }
        int16_t samples[DL1_FRAMES * 2];
        unsigned start = pos, end = FFMIN(pos + 25, song->length);
        while (pos < end) {
            while (i < song->count && song->events[i].time <= pos)
                midi_apply(s, song->events[i++]);
            unsigned until = i < song->count ? FFMIN(end, song->events[i].time) : end;
            tsf_render_short(s, samples + 96 * (pos - start), 48 * (until - pos), 0);
            pos = until;
        }
        if (speaker >= 0 && send(speaker, samples, 192 * (pos - start), MSG_NOSIGNAL) < 0)
            return 3;
    }
    return 0;
}
static int midi_play(int bank, off_t size) {
    struct midi_song song = {0};
    struct stat st;
    if (size <= 0 || size > MIDI_BYTES || fstat(bank, &st) || st.st_size != 5969788)
        return 2;
    uint8_t *data = malloc(size), *font = malloc(st.st_size);
    int rc = 2;
    if (data && font && pread(3, data, size, 0) == size && midi_parse(&song, data, size) &&
        pread(bank, font, st.st_size, 0) == st.st_size) {
        tsf *s = tsf_load_memory(font, st.st_size);
        if (s) {
            rc = midi_stream(s, &song);
            tsf_close(s);
        }
    }
    free(font);
    free(data);
    free(song.events);
    return rc;
}
