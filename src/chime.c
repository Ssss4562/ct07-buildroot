// Play local alert MP3s and files through the CT07 external speaker route.
// ALSA hooks own mixer controls. Close the PCM even on an interrupted ring.
#define _GNU_SOURCE
#include <alsa/asoundlib.h>
#include <mpg123.h>
#include "../audio/volume.h"
#include <signal.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
static volatile sig_atomic_t stop;
static void finish(int sig) {
    (void)sig;
    stop = 1;
}
int main(int argc, char **argv) {
    if (argc != 3 || access("/etc/ct07-buildroot", F_OK))
        return 2;
    int probe = !strcmp(argv[1], "--probe");
    int level = probe ? 1 : atoi(argv[1]);
    if (level < 1 || level > 5)
        return 2;
    signal(SIGTERM, finish);
    signal(SIGINT, finish);
    prctl(PR_SET_PDEATHSIG, SIGTERM);
    if (getppid() == 1)
        return 2;
    // Q8 gains for the three read-only alerts, leaving >1 dB peak margin.
    // Keep user recordings and custom MP3s at unity.
    int boost = !strcmp(argv[2], "/usr/share/ct07/Spark.mp3") ? 704 :
                !strcmp(argv[2], "/usr/share/ct07/Trill.mp3") ? 800 :
                !strcmp(argv[2], "/usr/share/ct07/Drop.mp3") ? 448 : 256;
    int fd = !strcmp(argv[2], "-") ? 0 : open(argv[2], O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    struct stat st;
    if (fd < 0 || fstat(fd, &st) || !S_ISREG(st.st_mode))
        return 2;
    int rc = 1, played = 0;
    snd_pcm_t *pcm = NULL;
    if (mpg123_init() != MPG123_OK)
        return 1;
    mpg123_handle *dec = mpg123_new(NULL, NULL);
    if (!dec || mpg123_open_fd(dec, fd) != MPG123_OK)
        goto done;
    long rate;
    int channels, format;
    if (mpg123_getformat(dec, &rate, &channels, &format) != MPG123_OK ||
        format != MPG123_ENC_SIGNED_16 || channels < 1 || channels > 2 || rate < 8000 ||
        rate > 48000)
        goto done;
    if (probe) {
        short buffer[1024];
        size_t bytes = 0;
        int r = mpg123_read(dec, (unsigned char *)buffer, sizeof buffer, &bytes);
        rc = !bytes || (r != MPG123_OK && r != MPG123_DONE);
        goto done;
    }
    if (stop || snd_pcm_open(&pcm, "default", SND_PCM_STREAM_PLAYBACK, 0) < 0)
        goto done;
    if (media_volume(level))
        goto done;
    if (snd_pcm_set_params(pcm, SND_PCM_FORMAT_S16_LE, SND_PCM_ACCESS_RW_INTERLEAVED, channels,
                           rate, 1, 100000) < 0)
        goto done;
    // Bound a custom notification even if the user picks a whole song.
    long remaining = !strcmp(argv[2], "/run/phone/.sms.mp3") ? 5 * rate : -1;
    while (!stop) {
        short buffer[1024];
        size_t bytes = 0;
        int r = mpg123_read(dec, (unsigned char *)buffer, sizeof buffer, &bytes);
        if (r != MPG123_OK && r != MPG123_DONE)
            break;
        if (boost != 256) {
            for (size_t i = 0; i < bytes / sizeof *buffer; i++) {
                int v = buffer[i] * boost / 256;
                buffer[i] = v < -32768 ? -32768 : v > 32767 ? 32767 : v;
            }
        }
        int left = bytes / (2 * channels);
        if (remaining >= 0) {
            if (left > remaining) left = remaining;
            remaining -= left;
        }
        short *p = buffer;
        while (left > 0 && !stop) {
            int n = snd_pcm_writei(pcm, p, left);
            if (n < 0 && snd_pcm_recover(pcm, n, 1) >= 0)
                continue;
            if (n <= 0)
                goto done;
            p += n * channels;
            left -= n;
            played = 1;
        }
        if (r == MPG123_DONE || remaining == 0) {
            rc = !played;
            break;
        }
    }
done:
    if (pcm) {
        if (!rc && !stop)
            snd_pcm_drain(pcm);
        else
            snd_pcm_drop(pcm);
        snd_pcm_close(pcm);
    }
    if (dec) {
        mpg123_close(dec);
        mpg123_delete(dec);
    }
    mpg123_exit();
    close(fd);
    return stop ? 0 : rc;
}
