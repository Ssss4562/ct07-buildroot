// Feed a single test tone to the synthesizer. Nothing opens the audio device.
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include "aligned.h"
#include "protocol.h"
static struct play_status state;
static int origin, target, speaker = 1, peak, bytes, seek_once;
static int ms(void) { return 0; }
static void report(int w, int h) { assert(!w && !h); }
static int control(int due) {
    if (seek_once && due >= 0) {
        target = 600;
        seek_once = 0;
        return 1;
    }
    return 0;
}
static struct dl1_output out;
static int consume(void *opaque, const int16_t *samples, unsigned frames) {
    assert(!opaque && frames == DL1_FRAMES);
    int size = 4 * frames;
    for (int i = 0; i < size / 2; i++) {
        int value = samples[i] < 0 ? -samples[i] : samples[i];
        if (value > peak)
            peak = value;
    }
    bytes += size;
    return 0;
}
static int capture(int fd, const int16_t *samples, int size, int flags) {
    assert(fd == speaker && flags == MSG_NOSIGNAL);
    assert(size > 0 && size <= DL1_FRAMES * 4 && !(size % 4));
    assert(!dl1_push(&out, samples, size / 4, consume, NULL));
    return size;
}
#define send capture
#define FFMIN(a, b) ((a) < (b) ? (a) : (b))
#include "midi.h"
int main(int argc, char **argv) {
    assert(argc == 2);
    // Format 1. Two tracks, a tempo change and a velocity-zero release via running status.
    uint8_t input[] = {'M',  'T',  'h',  'd',  0,    0,    0,    6,    0, 1,    0,   2,
                       0,    100,  'M',  'T',  'r',  'k',  0,    0,    0, 11,   100, 0xff,
                       0x51, 3,    0x0f, 0x42, 0x40, 100,  0xff, 0x2f, 0, 'M',  'T', 'r',
                       'k',  0,    0,    0,    15,   0,    0xc0, 0,    0, 0x90, 69,  80,
                       0x81, 0x48, 69,   0,    0,    0xff, 0x2f, 0};
    for (size_t i = 0; i < sizeof input; i++) {
        struct midi_song truncated = {0};
        assert(!midi_parse(&truncated, input, i));
        free(truncated.events);
    }
    struct midi_song song = {0};
    assert(midi_parse(&song, input, sizeof input));
    assert(song.length == 1500 && song.count == 6);
    free(song.events);
    FILE *f = tmpfile();
    assert(f && fileno(f) == 3 && fwrite(input, sizeof input, 1, f) == 1 && !fflush(f));
    int bank = open(argv[1], O_RDONLY);
    assert(bank >= 0 && !midi_play(bank, sizeof input));
    assert(!dl1_finish(&out, consume, NULL));
    assert(state.length == 1500 && bytes == 1500 * 192 && peak > 0 && peak < 32767);
    printf("MIDI format 1, tempo, running status, single tone peak %d OK\n", peak);
    bytes = peak = 0;
    seek_once = 1;
    assert(!midi_play(bank, sizeof input) && !seek_once && bytes == (150 + 900) * 192 && peak > 0);
    puts("MIDI seek and truncated inputs OK");
    close(bank);
    fclose(f);
}
