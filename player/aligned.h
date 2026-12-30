#pragma once
#include <stdint.h>
#include <string.h>

// The MTK I2S0/DL1 driver rounds each copy down to 64 bytes but reports the
// original count to ALSA. Deliver whole 25 ms periods, carrying any remainder.
enum { DL1_FRAMES = 1200, DL1_CHANNELS = 2 };
struct dl1_output {
    int16_t samples[DL1_FRAMES * DL1_CHANNELS];
    unsigned used;
};
_Static_assert(sizeof(((struct dl1_output *)0)->samples) % 64 == 0, "DL1 alignment");
typedef int (*dl1_writer)(void *, const int16_t *, unsigned);
static int dl1_push(struct dl1_output *out, const int16_t *samples, unsigned frames,
                    dl1_writer write_pcm, void *ctx) {
    while (frames) {
        unsigned n = DL1_FRAMES - out->used;
        if (n > frames)
            n = frames;
        memcpy(out->samples + out->used * DL1_CHANNELS, samples,
               n * DL1_CHANNELS * sizeof *samples);
        out->used += n;
        samples += n * DL1_CHANNELS;
        frames -= n;
        if (out->used == DL1_FRAMES) {
            if (write_pcm(ctx, out->samples, out->used))
                return -1;
            out->used = 0;
        }
    }
    return 0;
}
static int dl1_finish(struct dl1_output *out, dl1_writer write_pcm, void *ctx) {
    if (!out->used)
        return 0;
    memset(out->samples + out->used * DL1_CHANNELS, 0,
           (DL1_FRAMES - out->used) * DL1_CHANNELS * sizeof(int16_t));
    out->used = 0;
    return write_pcm(ctx, out->samples, DL1_FRAMES);
}
