#pragma once
#include <sys/stat.h>
#include <stddef.h>
#include <sys/statvfs.h>
#include <time.h>
// MediaTek AWB taps the FM I2S bus before the analogue output, never the microphone.
static struct {
    snd_pcm_t *pcm;
    int fd, dir;
    uint32_t bytes;
    char name[80], temp[84];
    time_t last;
} capture = {.fd = -1, .dir = -1};
static int fm_wav_header(void) {
    uint32_t n = capture.bytes;
    uint32_t h[] = {0x46464952, n + 36, 0x45564157, 0x20746d66, 16, 0x00020001,
                    48000,      192000, 0x00100004, 0x61746164, n};
    return pwrite(capture.fd, h, sizeof h, 0) == sizeof h;
}
static int fm_space(void) {
    struct statvfs v;
    return !fstatvfs(capture.dir, &v) && (uint64_t)v.f_bavail * v.f_frsize > 4 * 1024 * 1024;
}
static int fm_finish(void) {
    int saved = 0;
    if (capture.pcm)
        snd_pcm_close(capture.pcm);
    capture.pcm = NULL;
    if (capture.fd >= 0) {
        int ok = capture.bytes && !ftruncate(capture.fd, 44 + capture.bytes) && fm_wav_header() &&
                 !fsync(capture.fd);
        if (close(capture.fd))
            ok = 0;
        if (ok)
            saved = !linkat(capture.dir, capture.temp, capture.dir, capture.name, 0);
        unlinkat(capture.dir, capture.temp, 0);
        fsync(capture.dir);
    }
    if (capture.dir >= 0)
        close(capture.dir);
    capture.fd = capture.dir = -1;
    return saved;
}
static int fm_record(int freq, int test) {
    if (capture.fd >= 0)
        return 0;
    const char *path = test ? "/run/ct07-fm-test" : "/run/internal/Recordings";
    if (!test && access("/run/internal-ready", F_OK))
        return 0;
    if (mkdir(path, 0700) && errno != EEXIST)
        return 0;
    capture.dir = open(path, O_DIRECTORY | O_NOFOLLOW | O_RDONLY | O_CLOEXEC);
    capture.bytes = 0;
    if (capture.dir < 0 || !fm_space())
        goto fail;
    time_t t = time(NULL);
    char stamp[30];
    strftime(stamp, sizeof stamp, "%Y%m%d_%H%M%S", localtime(&t));
    for (int i = 0; i < 100; i++) {
        snprintf(capture.name, sizeof capture.name, "FM_%d.%d_%s_%02d.wav", freq / 10, freq % 10,
                 stamp, i);
        if (!faccessat(capture.dir, capture.name, F_OK, 0))
            continue;
        snprintf(capture.temp, sizeof capture.temp, ".%s", capture.name);
        capture.fd = openat(capture.dir, capture.temp,
                            O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
        if (capture.fd >= 0 || errno != EEXIST)
            break;
    }
    if (capture.fd < 0 || lseek(capture.fd, 44, SEEK_SET) != 44 ||
        snd_pcm_open(&capture.pcm, "hw:0,22", SND_PCM_STREAM_CAPTURE, SND_PCM_NONBLOCK) < 0 ||
        snd_pcm_set_params(capture.pcm, SND_PCM_FORMAT_S16_LE, SND_PCM_ACCESS_RW_INTERLEAVED, 2,
                           48000, 1, 160000) < 0 ||
        snd_pcm_start(capture.pcm) < 0)
        goto fail;
    capture.last = time(NULL);
    return 1;
fail:
    fm_finish();
    return 0;
}
static int fm_drain(void) {
    for (int i = 0; i < 10; i++) {
        int16_t samples[2048] = {0};
        snd_pcm_sframes_t n = snd_pcm_readi(capture.pcm, samples, 1024);
        if (n == -EAGAIN || n == 0)
            return time(NULL) <= capture.last + 4;
        if (n < 0 || capture.bytes >= 0x7ff00000u)
            return 0;
        capture.last = time(NULL);
        uint32_t before = capture.bytes;
        if (write(capture.fd, samples, 4 * n) != 4 * n)
            return 0;
        capture.bytes += 4 * n;
        if ((capture.bytes >> 20) != (before >> 20) && (!fm_space() || !fm_wav_header()))
            return 0;
    }
    return 1;
}
