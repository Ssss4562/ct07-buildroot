#define main ct07_entrypoint
#include "../../src/phone.c"
#undef main
#include <assert.h>
int main(int argc, char **argv) {
    assert(argc >= 2);
    movie.f = fopen(argv[1], "wbx");
    assert(movie.f);
    movie.dir = open(".", O_RDONLY | O_DIRECTORY);
    if (argc > 2) {
        assert(!snd_pcm_open(&movie.mic, "null", SND_PCM_STREAM_CAPTURE, SND_PCM_NONBLOCK));
        assert(!snd_pcm_set_params(movie.mic, SND_PCM_FORMAT_S16_LE, SND_PCM_ACCESS_RW_INTERLEAVED,
                                   1, 16000, 1, 400000));
        snd_pcm_start(movie.mic);
    }
    memset(still, 128, sizeof still);
    for (unsigned i = 0; i < 640 * 480; i++)
        still[i] = i % 233;
    avi_header(0, 0);
    for (tick = 0; tick <= 2100; tick += 50)
        movie_update();
    movie_stop();
    assert(cam_saved == 2);
}
