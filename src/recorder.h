#pragma once
#include <sys/statvfs.h>
static const char *recordings_path(void) {
    return !access("/run/internal-ready", F_OK) ? "/run/internal/Recordings"
           : !access("/etc/ct07-volumes", F_OK) ? NULL
                                                : "/run/phone/Recordings";
}
static int prepare_recordings(void) {
    const char *dir = recordings_path();
    if (!dir || (mkdir(dir, 0700) && errno != EEXIST))
        return -1;
    return open(dir, O_DIRECTORY | O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
}
struct recording {
    int dir, fd;
    char tmp[64], name[64];
};
static struct recording voice = {.fd = -1, .dir = -1};
static int recording_begin(int dir, time_t now) {
    struct statvfs space;
    if (dir < 0)
        return 0;
    if (fstatvfs(dir, &space) || (uint64_t)space.f_bavail * space.f_frsize < 1024 * 1024) {
        close(dir);
        return 0;
    }
    char stamp[32];
    strftime(stamp, sizeof stamp, "REC_%Y%m%d_%H%M%S", localtime(&now));
    for (int i = 0; i < 100; i++) {
        snprintf(voice.name, sizeof voice.name, "%s_%02d.wav", stamp, i);
        snprintf(voice.tmp, sizeof voice.tmp, ".%s_%02d.part", stamp, i);
        if (!faccessat(dir, voice.name, F_OK, 0))
            continue;
        int fd = openat(dir, voice.tmp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
        if (fd < 0 && errno == EEXIST)
            continue;
        if (fd < 0)
            break;
        // A shared file offset keeps the child PCM stream after the WAV header.
        if (lseek(fd, 44, SEEK_SET) != 44) {
            close(fd);
            unlinkat(dir, voice.tmp, 0);
            break;
        }
        voice.dir = dir;
        voice.fd = fd;
        return 1;
    }
    close(dir);
    return 0;
}
static int recording_finish(int success) {
    if (voice.fd < 0)
        return 0;
    struct stat st;
    int ok = success && !fstat(voice.fd, &st) && st.st_size > 44 && st.st_size < (16 << 20);
    if (ok) {
        uint32_t size = (st.st_size - 44) & ~1u;
        uint32_t header[] = {0x46464952, 36 + size, 0x45564157, 0x20746d66, 16,  0x00010001,
                             16000,      32000,     0x00100002, 0x61746164, size};
        ok = size && !ftruncate(voice.fd, 44 + size) &&
             pwrite(voice.fd, header, sizeof header, 0) == sizeof header && !fsync(voice.fd);
    }
    if (close(voice.fd))
        ok = 0;
    if (ok)
        ok = !linkat(voice.dir, voice.tmp, voice.dir, voice.name, 0);
    unlinkat(voice.dir, voice.tmp, 0);
    fsync(voice.dir);
    close(voice.dir);
    voice.fd = voice.dir = -1;
    return ok;
}
