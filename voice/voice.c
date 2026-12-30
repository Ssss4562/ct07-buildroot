// CT07. The audio route and speech sequence follow mtk-oss/components/audio SPEC section 7.
#include <alsa/asoundlib.h>
#include <signal.h>
#include <sys/prctl.h>
#include <stdint.h>
#include "audio_ccci.h"
#include "settings.h"
#include "../audio/jack.h"
static int fd = -1;
static int command(uint16_t msg, uint16_t arg, uint32_t extra, const unsigned char *p, size_t n,
                   int ack) {
    unsigned char packet[AUDIO_CCCI_MTU] = {0};
    struct audio_ccci_header h = {.channel = AUDIO_CCCI_CHANNEL_PCM_TX};
    if (n > sizeof packet - 22)
        return -1;
    if (n) {
        uint16_t hdr[] = {0xa2a2, arg, n};
        arg = n + 6;
        h.data[1] = arg;
        h.reserved = ((uint32_t)msg << 16) | arg;
        memcpy(packet + 16, hdr, 6);
        memcpy(packet + 22, p, n);
    } else {
        h.data[0] = 0xffffffffu;
        h.data[1] = ((uint32_t)msg << 16) | arg;
        h.reserved = extra;
    }
    memcpy(packet, &h, 16);
    int len = n ? 22 + n : 16;
    if (write(fd, packet, len) != len) {
        perror("CCCI write");
        return -1;
    }
    if (!ack)
        return 0;
    struct pollfd f = {fd, POLLIN, 0};
    for (int i = 0; i < 5 && poll(&f, 1, 350) > 0; i++) {
        int count = read(fd, packet, sizeof packet);
        if (count < 16)
            break;
        memcpy(&h, packet, 16);
        fprintf(stderr, "speech %04x rx %08x %08x %08x\n", msg, h.data[0], h.data[1], h.reserved);
        if ((h.data[0] == 0xffffffffu && (h.data[1] >> 16) == (msg | 0x8000)) ||
            h.reserved == (((uint32_t)msg << 16) | arg))
            return 0;
    }
    fprintf(stderr, "no acknowledgement %04x\n", msg);
    return -1;
}
static snd_pcm_t *pcm[2];
static int link_open(int stream) {
    snd_pcm_t *p = NULL;
    int e = snd_pcm_open(&p, "hw:0,2", stream, SND_PCM_NONBLOCK);
    if (e < 0)
        return e;
    pcm[stream] = p;
    snd_pcm_hw_params_t *hw;
    snd_pcm_hw_params_alloca(&hw);
    if ((e = snd_pcm_hw_params_any(p, hw)) < 0 ||
        (e = snd_pcm_hw_params_set_access(p, hw, SND_PCM_ACCESS_RW_INTERLEAVED)) < 0 ||
        (e = snd_pcm_hw_params_set_format(p, hw, SND_PCM_FORMAT_S16_LE)) < 0 ||
        (e = snd_pcm_hw_params_set_channels(p, hw, 2)) < 0 ||
        (e = snd_pcm_hw_params_set_rate(p, hw, 16000, 0)) < 0 ||
        (e = snd_pcm_hw_params_set_period_size(p, hw, 1024, 0)) < 0 ||
        (e = snd_pcm_hw_params_set_periods(p, hw, 2, 0)) < 0 || (e = snd_pcm_hw_params(p, hw)) < 0)
        return e;
    return 0;
}
static int say(int msg, int p, int ack) { return command(msg, p, 0, NULL, 0, ack); }
static snd_ctl_t *ctl;
static unsigned saved[64], changed[64];
static int mix(int id, int item) {
    snd_ctl_elem_value_t *v;
    snd_ctl_elem_value_alloca(&v);
    snd_ctl_elem_value_set_numid(v, id);
    if (snd_ctl_elem_read(ctl, v) < 0)
        return -1;
    if (!changed[id])
        saved[id] = snd_ctl_elem_value_get_enumerated(v, 0);
    changed[id] = 1;
    snd_ctl_elem_value_set_enumerated(v, 0, item);
    return snd_ctl_elem_write(ctl, v) < 0 ? -1 : 0;
}
static volatile sig_atomic_t stop;
static void finish(int sig) {
    (void)sig;
    stop = 1;
}
static int setup(int jack) {
    if (say(0x2f04, 0, 0) || say(0x2f10, 16000, 0))
        return -1;
    if (command(0x2f71, 7, 0, speech_custom_default, 1444, 1) ||
        command(0x2f77, 17, 0, speech_hac_param_custom_default, 604, 1) ||
        command(0x2f73, 7, 0, wb_speech_custom_default, 2416, 1))
        return -1;
    return command(0x2f24, 0xffbf, 0xffffff9e, NULL, 0, 0) || say(0x2f22, jack != JACK_NONE, 1);
}
#include "route.h"
int main(int argc, char **argv) {
    if (argc != 2)
        return 2;
    int live = !strcmp(argv[1], "--call");
    if (!live && strcmp(argv[1], "--check"))
        return 2;
    signal(SIGTERM, finish);
    signal(SIGINT, finish);
    prctl(PR_SET_PDEATHSIG, SIGTERM);
    if (getppid() == 1)
        return 2;
    fd = open(AUDIO_CCCI_AUD_DEV, O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        perror("speech");
        return 1;
    }
    int init = say(0x2f76, 0, 1);
    int err = link_open(1);
    if (!err)
        err = link_open(0);
    if (!err)
        err = snd_pcm_start(pcm[1]);
    if (!err) {
        short zero[2048] = {0};
        int n = snd_pcm_writei(pcm[0], zero, 1024);
        err = n < 0 ? n : 0;
    }
    fprintf(stderr, "Voice_MD1 init=%d pcm=%d %s\n", init, err, snd_strerror(err));
    if (!init && !err && !stop) {
        err = snd_ctl_open(&ctl, "hw:0", 0);
        int jack = live ? jack_type() : JACK_NONE;
        if (jack < 0) jack = JACK_NONE;
        if (!err && live) {
            // Stock call gain 144 -> 6dB + 16dB.
            err = mix(55, 1) || mix(32, 1) || mix(33, 1) || mix(24, 1) || mix(25, 1) ||
                  mic_on(jack);
        }
        if (!err)
            err = setup(jack);
        if (!err && live && !stop) {
            int db = 18, muted = 0;
            err = say(0x2f20, 0, 1) || volume(jack, db) || say(0x2f05, 0, 0) || say(0x2f01, 64, 0) ||
                  say(0x2f04, 0, 0) || say(0x2f02, 0, 0) || output_on(jack);
            if (!err)
                puts("voice ready");
            fflush(stdout);
            struct pollfd in = {0, POLLIN, 0};
            while (!err && !stop) {
                int next = jack_type();
                if (next >= 0 && next != jack) {
                    err = switch_route(jack, next, db, muted);
                    if (err) break;
                    jack = next;
                }
                if (poll(&in, 1, 120) <= 0)
                    continue;
                char k;
                if (read(0, &k, 1) != 1 || k == 'q')
                    break;
                if (k == 'm') {
                    muted = !muted;
                    say(0x2f02, muted, 0);
                }
                if (k == '+' && db > 8)
                    volume(jack, db -= 2);
                if (k == '-' && db < 38)
                    volume(jack, db += 2);
            }
            output_off();
            say(0x2f21, 0, 1);
        }
        if (ctl) {
            int order[] = {3, 1, 2, 38, 19, 16, 15, 28, 25, 24, 33, 32, 55, 8, 6, 7, 12};
            for (unsigned i = 0; i < sizeof order / sizeof *order; i++) {
                int id = order[i];
                if (changed[id])
                    mix(id, saved[id]);
            }
            snd_ctl_close(ctl);
        }
    }
    for (int i = 0; i < 2; i++)
        if (pcm[i]) {
            snd_pcm_drop(pcm[i]);
            snd_pcm_close(pcm[i]);
        }
    close(fd);
    return err || init;
}
