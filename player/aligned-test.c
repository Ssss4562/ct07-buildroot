#include "aligned.h"
#include <assert.h>
#include <stdio.h>

// Check sample continuity across variable-size 44.1 -> 48 kHz resampler
// packets, including split stereo writes and final zero padding.
static unsigned sent, received;
static int16_t pattern(unsigned i) {
    return (int16_t)(i * 13 + 1);
}
static int verify(void *ctx, const int16_t *samples, unsigned frames) {
    (void)ctx;
    assert(frames && !(frames * DL1_CHANNELS * sizeof *samples % 64));
    for (unsigned i = 0; i < frames * DL1_CHANNELS; i++, received++)
        assert(samples[i] == (received < sent ? pattern(received) : 0));
    return 0;
}
int main(void) {
    struct dl1_output out = {0};
    int16_t samples[8192 * DL1_CHANNELS];
    unsigned lengths[] = {1254, 1253, 1254, 1, 1199, 1152, 1024, 8192, 4800, 3};
    for (int i = 0; i < 1500; i++) {
        unsigned n = lengths[i % 10];
        for (unsigned j = 0; j < n * DL1_CHANNELS; j++)
            samples[j] = pattern(sent++);
        assert(dl1_push(&out, samples, n, verify, NULL) == 0);
        assert(sent == received + out.used * DL1_CHANNELS);
    }
    assert(!dl1_finish(&out, verify, NULL));
    assert(!out.used && received >= sent && received - sent < DL1_FRAMES * DL1_CHANNELS);
    puts("DL1: aligned stereo, no lost samples, clean final padding OK");
}
