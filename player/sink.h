#pragma once
#include "aligned.h"
#include "../audio/jack.h"
#include <alsa/asoundlib.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>

// Shared by the file player and CT Apps. Only this process opens audio devices.
static volatile sig_atomic_t pcm_stopping;
static void pcm_interrupt(int sig) {
    (void)sig;
    pcm_stopping=1;
}
static void close_pcm(snd_pcm_t **pcm) {
    if (*pcm) {
        snd_pcm_drop(*pcm);
        snd_pcm_close(*pcm);
        *pcm = NULL;
    }
}
static int write_pcm(void *ctx, const int16_t *samples, unsigned frames) {
    snd_pcm_t *pcm = ctx;
    while (frames && !pcm_stopping) {
        snd_pcm_sframes_t written = snd_pcm_writei(pcm, samples, frames);
        if (written < 0 && snd_pcm_recover(pcm, written, 1) >= 0)
            continue;
        if (written <= 0 || written % 16)
            return -1;
        samples += 2 * written;
        frames -= written;
    }
    return 0;
}
// Only the PCM sink needs access to the sound device. It never parses a media file.
static int bluetooth_socket(void) {
    struct sockaddr_un a = {.sun_family=AF_UNIX, .sun_path="/run/bt-pcm"};
    if (access(a.sun_path,F_OK)) return -1;
    int s = socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC|SOCK_NONBLOCK,0);
    if (s >= 0 && connect(s,(struct sockaddr *)&a,sizeof a)) {
        close(s);
        return -1;
    }
    return s;
}
static int sink(int fd, int silence, int level) {
    snd_pcm_t *pcm = NULL;
    int16_t block[8192 * 2];
    struct dl1_output out = {0};
    int bt = bluetooth_socket();
    int ok = 0, wired = bt >= 0 ? 2 : jack_connected(), blocked = 0;
    if (setenv("ALSA_CONFIG_PATH", "/usr/share/alsa/alsa.conf:/ct07-system/ct07-player/wired.conf",
               1))
        return 1;
    for (;;) {
        struct pollfd input = {.fd = fd, .events = POLLIN};
        int ready = poll(&input, 1, 80);
        if (pcm_stopping || ready < 0)
            break;
        if (bt >= 0 && access("/run/bt-pcm", F_OK)) {
            close(bt);
            bt = -1;
        }
        if (bt < 0) bt = bluetooth_socket();
        int now = bt >= 0 ? 2 : jack_connected();
        if (now != wired && now >= 0) {
            close_pcm(&pcm);
            out.used = 0;
            if (wired > 0 && now != 2) {
                // Refuse to send queued audio to the speaker until explicit resume.
                blocked = 1;
                if (send(fd, "P", 1, MSG_NOSIGNAL) != 1)
                    break;
            }
            wired = now;
        }
        if (!ready)
            continue;
        int n = recv(fd, block, sizeof block, 0);
        if (n <= 0 || pcm_stopping)
            break;
        if (n == 1) {
            if (*(uint8_t *)block >= '1' && *(uint8_t *)block <= '5')
                level = *(uint8_t *)block - '0';
            else if (*(uint8_t *)block == 'c')
                blocked = 0;
            else {
                close_pcm(&pcm);
                if (bt >= 0) send(bt, ".", 1, MSG_NOSIGNAL);
                out.used = 0;
            }
            continue;
        }
        if (blocked || wired < 0)
            continue;
        if (silence) memset(block, 0, n);
        if (bt >= 0) {
            static const int gain[] = {0, 29, 145, 457, 725, 1024};
            for (int i=0; i<n/2; i++) block[i] = block[i] * gain[level] / 1024;
            struct pollfd writable = {bt, POLLOUT, 0};
            if (poll(&writable,1,160) <= 0 || send(bt,block,n,MSG_NOSIGNAL) != n) {
                close(bt);
                bt = -1;
                blocked = 1;
                if (send(fd,"P",1,MSG_NOSIGNAL) != 1) break;
            }
            continue;
        }
        if (!pcm && (snd_pcm_open(&pcm, wired ? "ct07_headphones" : "default",
                                  SND_PCM_STREAM_PLAYBACK, 0) < 0 ||
                     snd_pcm_set_params(pcm, SND_PCM_FORMAT_S16_LE, SND_PCM_ACCESS_RW_INTERLEAVED,
                                        2, 48000, 1, 100000) < 0)) {
            ok = 1;
            break;
        }

        if (n % 4 || dl1_push(&out, block, n / 4, write_pcm, pcm)) {
            ok = 1;
            break;
        }
    }
    if (bt >= 0) {
        if (pcm_stopping || ok) send(bt, ".", 1, MSG_NOSIGNAL);
        close(bt);
    }
    if (pcm) {
        if (!pcm_stopping && !ok && dl1_finish(&out, write_pcm, pcm))
            ok = 1;
        if (!pcm_stopping && !ok) {
            // At EOF the DL1 interrupt keeps consuming whole periods. Replace
            // the ring with silence as the final samples play, then stop it
            // before the next interrupt can read past the data we supplied.
            snd_pcm_uframes_t buffer, period;
            if (snd_pcm_get_params(pcm, &buffer, &period) < 0 || !buffer || buffer > 48000) {
                snd_pcm_drain(pcm);
            } else {
                memset(out.samples, 0, sizeof out.samples);
                for (snd_pcm_uframes_t i = 0; i < buffer && !pcm_stopping; i += DL1_FRAMES) {
                    if (write_pcm(pcm, out.samples, DL1_FRAMES)) {
                        ok = 1;
                        break;
                    }
                }
            }
        }
        snd_pcm_drop(pcm);
        snd_pcm_close(pcm);
    }
    return ok;
}
