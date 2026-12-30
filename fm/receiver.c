// CT07 Linux 3.18 MT6627 receive-only ABI. UI commands and reports use fd 3.
#include <alsa/asoundlib.h>
#include <poll.h>
#include <stdint.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include "../audio/jack.h"
#include "protocol.h"
#include "record.h"
static int loud, legacy, antenna;

#define FM_IO(n) _IOWR(0xf5, n, void *)
struct tune {
    uint8_t err, band, space, hilo;
    uint16_t freq;
};
struct quality {
    int32_t rssi;
    uint16_t freq;
    int32_t valid;
};
_Static_assert(sizeof(struct tune) == 6 && sizeof(struct quality) == 12, "MTK FM ABI");
static int fm;
static int control(unsigned long op, int v) { return ioctl(fm, op, &v); }
static int tune(int freq, int power) {
    struct tune t = {0, 1, 1, 0, freq};
    return ioctl(fm, power ? FM_IO(0) : FM_IO(2), &t) < 0 || t.err;
}
static int connected(void) {
    struct pollfd p = {3, POLLIN, 0};
    return poll(&p, 1, 0) >= 0 && !(p.revents & (POLLERR | POLLHUP | POLLNVAL)) &&
           jack_connected() == antenna;
}
static int report(struct fm_status *s) {
    size_t bytes = legacy ? offsetof(struct fm_status, recording) : sizeof *s;
    s->recording = capture.fd >= 0;
    s->seconds = capture.bytes / 192000;
    return send(3, s, bytes, MSG_NOSIGNAL | MSG_DONTWAIT) == (ssize_t)bytes;
}
// Both outputs share the DAC. Keep headphone gain unchanged when enabling the PA.
static int speaker_set(snd_ctl_t *ctl, int on) {
    snd_ctl_elem_value_t *v;
    snd_ctl_elem_value_alloca(&v);
    snd_ctl_elem_value_set_interface(v, SND_CTL_ELEM_IFACE_MIXER);
    snd_ctl_elem_value_set_name(v, "Ext_Speaker_Amp_Switch");
    snd_ctl_elem_value_set_enumerated(v, 0, on);
    if (snd_ctl_elem_write(ctl, v) < 0 || snd_ctl_elem_read(ctl, v) < 0)
        return -1;
    return snd_ctl_elem_value_get_enumerated(v, 0) == (unsigned)on ? 0 : -1;
}

static int listen_fm(int freq, int volume, int silent, snd_ctl_t *ctl) {
    static const int levels[] = {0, 1, 4, 7, 10, 13};
    struct fm_status s = {.freq = freq, .level = volume, .rssi = -120};
    s.speaker = loud;
    if (control(FM_IO(30), !antenna) < 0 || !connected() || speaker_set(ctl, loud) < 0)
        return 1;
    int candidate = freq, remaining = 0, direction = 0;
    for (;;) {
        if (!connected() || control(FM_IO(4), silent ? 0 : levels[s.level]) < 0 ||
            control(FM_IO(6), silent) < 0)
            return 1;
        if (ioctl(fm, FM_IO(7), &s.rssi) < 0 || !report(&s))
            return 1;
        s.scanned = s.count = 0;
        struct pollfd p = {3, POLLIN, 0};
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        time_t last = ts.tv_sec;
        for (;;) {
            if (poll(&p, 1, capture.fd >= 0 ? 10 : loud ? 50 : 200) != 0)
                break;
            if (!connected())
                return 0;
            if (capture.fd >= 0 && !fm_drain()) {
                fm_finish();
                s.saved = -1;
                if (!report(&s))
                    return 1;
            }
            clock_gettime(CLOCK_MONOTONIC, &ts);
            if (ts.tv_sec != last) {
                last = ts.tv_sec;
                if (ioctl(fm, FM_IO(7), &s.rssi) < 0 || !report(&s))
                    return 1;
            }
        }
        int cmd;
        if (recv(3, &cmd, sizeof cmd, MSG_TRUNC) != sizeof cmd)
            return 0;
        s.missed = 0;
        if (cmd >= 1 && cmd <= 5) {
            s.level = cmd;
            continue;
        }
        if (cmd == FM_OUTPUT && antenna) {
            // Keep the cable as the long antenna on both routes.
            if (control(FM_IO(6), 1) < 0 || !connected() || speaker_set(ctl, !loud) < 0)
                return 1;
            s.speaker = loud = !loud;
            continue;
        }
        if (cmd == FM_RECORD) {
            if (capture.fd < 0) {
                s.saved = fm_record(s.freq, silent) ? 0 : -1;
                snprintf(s.filename, sizeof s.filename, "%s", capture.name);
            }
            continue;
        }
        if (cmd == FM_END_RECORD) {
            if (capture.fd >= 0)
                s.saved = fm_finish() ? 1 : -1;
            continue;
        }
        if (capture.fd >= 0 ||
            (cmd != FM_SCAN && cmd != FM_NEXT && cmd != FM_PREV && !fm_valid(cmd)))
            continue;
        s.saved = 0;
        if (control(FM_IO(6), 1) < 0)
            return 1;
        if (cmd == FM_SCAN) {
            s.count = s.scanned = 0;
            s.seeking = 2;
            if (!report(&s))
                return 1;
            for (int i = FM_LOW; i <= FM_HIGH; i++) {
                if (!connected())
                    return 0;
                if (poll(&p, 1, 0) > 0)
                    break;
                struct quality q = {.freq = i * 10};
                if (ioctl(fm, FM_IO(63), &q) < 0)
                    return 1;
                if (q.valid)
                    s.stations[s.count++] = i;
                if (++s.scanned % 8 == 0 && !report(&s))
                    return 1;
            }
            s.seeking = 0;
            if (s.scanned == FM_COUNT && s.count)
                s.freq = s.stations[0];
            else if (s.scanned == FM_COUNT)
                s.missed = 1;
            else
                s.scanned = 0;
        } else if (cmd == FM_NEXT || cmd == FM_PREV) {
            // The MT6627 driver has no hardware seek callback. Use its station
            // quality test at 10 kHz units and limit each search to one lap.
            direction = cmd == FM_NEXT ? 1 : -1;
            candidate = s.freq;
            remaining = FM_HIGH - FM_LOW;
            s.seeking = 1;
            if (!report(&s))
                return 1;
            while (remaining--) {
                if (!connected())
                    return 0;
                if (poll(&p, 1, 0) > 0)
                    break;
                candidate = fm_step(candidate, direction);
                struct quality q = {.freq = candidate * 10};
                if (ioctl(fm, FM_IO(63), &q) < 0)
                    return 1;
                if (q.valid) {
                    s.freq = candidate;
                    break;
                }
            }
            s.missed = remaining < 0;
            s.seeking = 0;
        } else if (fm_valid(cmd))
            s.freq = cmd;
        if (tune(s.freq, 0))
            return 1;
    }
}
int main(int argc, char **argv) {
    if (argc != 3 && argc != 4)
        return 1;
    legacy = argc == 3;
    int freq = atoi(argv[1]), level = atoi(argv[2]),
        silent = !legacy && !strcmp(argv[3], "--silent");
    antenna = jack_connected();
    loud = silent ? antenna == 0 : !legacy && !strcmp(argv[3], "--speaker");
    if (antenna < 0 || (!antenna && !loud) || !fm_valid(freq) || level < 1 || level > 5 || !connected())
        return 1;
    fm = open("/dev/fm", O_RDWR | O_CLOEXEC);
    if (fm < 0)
        return 1;
    int rc = 1;
    snd_pcm_t *pcm = NULL;
    snd_ctl_t *ctl = NULL;
    snd_ctl_elem_id_t *id;
    snd_ctl_elem_id_alloca(&id);
    snd_ctl_elem_id_set_interface(id, SND_CTL_ELEM_IFACE_MIXER);
    snd_ctl_elem_id_set_name(id, "Ext_Speaker_Amp_Switch");
    if (snd_ctl_open(&ctl, "hw:0", 0) < 0 || snd_ctl_elem_lock(ctl, id) < 0) {
        if (ctl)
            snd_ctl_close(ctl);
        close(fm);
        return 1;
    }
    snd_ctl_elem_value_t *previous;
    snd_ctl_elem_value_alloca(&previous);
    snd_ctl_elem_value_set_id(previous, id);
    if (snd_ctl_elem_read(ctl, previous) < 0) {
        snd_ctl_close(ctl);
        close(fm);
        return 1;
    }
    if (speaker_set(ctl, 0) == 0 && !tune(freq, 1) && control(FM_IO(6), 1) >= 0 &&
        control(FM_IO(4), 0) >= 0 && connected() &&
        snd_pcm_open(&pcm, "ct07_fm", SND_PCM_STREAM_PLAYBACK, 0) >= 0 &&
        snd_pcm_set_params(pcm, SND_PCM_FORMAT_S16_LE, SND_PCM_ACCESS_RW_INTERLEAVED, 2, 48000, 1,
                           100000) >= 0)
        rc = listen_fm(freq, level, silent, ctl);
    control(FM_IO(6), 1);
    if (speaker_set(ctl, 0) < 0)
        rc = 1;
    if (capture.pcm) {
        snd_pcm_close(capture.pcm);
        capture.pcm = NULL;
    }
    if (pcm)
        snd_pcm_close(pcm);
    if (snd_ctl_elem_value_get_enumerated(previous, 0) && speaker_set(ctl, 1) < 0)
        rc = 1;
    snd_ctl_close(ctl);
    control(FM_IO(1), 0);
    fm_finish();
    close(fm);
    return rc;
}
