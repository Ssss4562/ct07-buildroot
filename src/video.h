// Interleaved MJPEG / 16 kHz PCM AVI. CT07 is little-endian.
#include <sys/statvfs.h>
enum { MOV_FPS = 10, MOV_MAX = MOV_FPS * 600, MOV_SAMPLES = 16000 / MOV_FPS };
static struct {
    FILE *f;
    snd_pcm_t *mic;
    int dir, frames, count;
    int64_t start;
    long movi;
    char name[80];
    uint32_t index[2 * MOV_MAX][4];
} movie;
static int video_mode;
static void avi_u32(uint32_t n) { fwrite(&n, 4, 1, movie.f); }
static void avi_id(const char *id) { fwrite(id, 1, 4, movie.f); }
static void avi_header(long end, long index) {
    int audio = movie.mic != NULL;
    int extra = audio ? 100 : 0;
    avi_id("RIFF");
    avi_u32(end ? end - 8 : 0);
    avi_id("AVI ");
    avi_id("LIST");
    avi_u32(192 + extra);
    avi_id("hdrl");
    avi_id("avih");
    avi_u32(56);
    avi_u32(1000000 / MOV_FPS);
    avi_u32(0);
    avi_u32(0);
    avi_u32(0x110);
    avi_u32(movie.frames);
    avi_u32(0);
    avi_u32(1 + audio);
    avi_u32(262144);
    avi_u32(W);
    avi_u32(H);
    for (int i = 0; i < 4; i++)
        avi_u32(0);
    avi_id("LIST");
    avi_u32(116);
    avi_id("strl");
    avi_id("strh");
    avi_u32(56);
    avi_id("vids");
    avi_id("MJPG");
    avi_u32(0);
    avi_u32(0);
    avi_u32(0);
    avi_u32(1);
    avi_u32(MOV_FPS);
    avi_u32(0);
    avi_u32(movie.frames);
    avi_u32(262144);
    avi_u32(UINT32_MAX);
    avi_u32(0);
    avi_u32(0);
    avi_u32(W | (H << 16));
    avi_id("strf");
    avi_u32(40);
    avi_u32(40);
    avi_u32(W);
    avi_u32(H);
    avi_u32(1 | (24 << 16));
    avi_id("MJPG");
    avi_u32(W * H * 3);
    for (int i = 0; i < 4; i++)
        avi_u32(0);
    if (audio) {
        avi_id("LIST");
        avi_u32(92);
        avi_id("strl");
        avi_id("strh");
        avi_u32(56);
        avi_id("auds");
        for (int i = 0; i < 4; i++)
            avi_u32(0);
        avi_u32(2);
        avi_u32(32000);
        avi_u32(0);
        avi_u32(movie.frames * MOV_SAMPLES);
        avi_u32(MOV_SAMPLES * 2);
        avi_u32(UINT32_MAX);
        avi_u32(2);
        avi_u32(0);
        avi_u32(0);
        avi_id("strf");
        avi_u32(16);
        avi_u32(1 | (1 << 16));
        avi_u32(16000);
        avi_u32(32000);
        avi_u32(2 | (16 << 16));
    }
    avi_id("LIST");
    movie.movi = ftell(movie.f) + 4;
    avi_u32(index ? index - movie.movi : 4);
    avi_id("movi");
}
static void avi_chunk(const char *id, const void *buf, unsigned size) {
    uint32_t *entry = movie.index[movie.count++];
    memcpy(entry, id, 4);
    entry[1] = 0x10;
    entry[2] = ftell(movie.f) - movie.movi;
    entry[3] = size;
    avi_id(id);
    avi_u32(size);
    fwrite(buf, 1, size, movie.f);
    if (size & 1)
        fputc(0, movie.f);
}
static void movie_stop(void) {
    if (!movie.f)
        return;
    FILE *f = movie.f;
    long index = ftell(f);
    avi_id("idx1");
    avi_u32(movie.count * 16);
    fwrite(movie.index, 16, movie.count, f);
    long end = ftell(f);
    int ok = movie.frames && index > 0 && end > index && !ferror(f) && !fseek(f, 0, SEEK_SET);
    if (ok) {
        avi_header(end, index);
        ok = !ferror(f) && !fflush(f) && !fsync(fileno(f));
    }
    if (fclose(f))
        ok = 0;
    if (movie.mic)
        snd_pcm_close(movie.mic);
    if (!ok)
        unlinkat(movie.dir, movie.name, 0);
    else
        fsync(movie.dir);
    close(movie.dir);
    movie.f = NULL;
    movie.mic = NULL;
    cam_saved = ok ? 2 : -1;
    shot_tick = tick;
}
static int movie_space(int fd) {
    struct statvfs space;
    return !fstatvfs(fd, &space) && (uint64_t)space.f_bavail * space.f_frsize > (8u << 20);
}
static void movie_start(void) {
    if (movie.f || !cam_seq || cam_switching || shutter_pid)
        return;
    cam_saved = -1;
    shot_tick = tick;
    const char *path = !access("/run/internal-ready", F_OK) ? "/run/internal/Videos"
                       : !access("/run/card-ready", F_OK)   ? "/run/card/Videos"
                                                            : "/run/phone/Videos";
    if (access("/run/internal-ready", F_OK) && access("/run/card-ready", F_OK) &&
        access("/run/persistent", F_OK))
        return;
    if (mkdir(path, 0700) && errno != EEXIST)
        return;
    int dir = open(path, O_DIRECTORY | O_NOFOLLOW | O_RDONLY | O_CLOEXEC);
    if (dir < 0)
        return;
    if (!movie_space(dir)) {
        close(dir);
        return;
    }
    char stamp[40];
    time_t t = time(NULL);
    strftime(stamp, sizeof stamp, "VID_%Y%m%d_%H%M%S", localtime(&t));
    int fd = -1;
    for (int i = 0; i < 100; i++) {
        snprintf(movie.name, sizeof movie.name, "%s_%02d.avi", stamp, i);
        fd = openat(dir, movie.name, O_CREAT | O_EXCL | O_WRONLY | O_NOFOLLOW | O_CLOEXEC, 0600);
        if (fd >= 0 || errno != EEXIST)
            break;
    }
    if (fd < 0) {
        close(dir);
        return;
    }
    movie.f = fdopen(fd, "wb");
    if (!movie.f) {
        close(fd);
        unlinkat(dir, movie.name, 0);
        close(dir);
        return;
    }
    movie.dir = dir;
    movie.count = movie.frames = 0;
    snd_pcm_t *mic = NULL;
    if (snd_pcm_open(&mic, capture_pcm(), SND_PCM_STREAM_CAPTURE, SND_PCM_NONBLOCK) >= 0) {
        if (snd_pcm_set_params(mic, SND_PCM_FORMAT_S16_LE, SND_PCM_ACCESS_RW_INTERLEAVED, 1, 16000,
                               1, 400000) < 0 ||
            snd_pcm_start(mic) < 0)
            snd_pcm_close(mic);
        else
            movie.mic = mic;
    }
    avi_header(0, 0);
    movie.start = tick;
    cam_saved = 0;
}
static void movie_update(void) {
    if (!movie.f)
        return;
    int due = (tick - movie.start) * MOV_FPS / 1000;
    if (due <= movie.frames)
        return;
    if (due - movie.frames > 10 || !movie_space(movie.dir) || ftell(movie.f) > (512L << 20)) {
        movie_stop();
        return;
    }
    unsigned long size = 0;
    unsigned char *jpeg = camera_jpeg(cam_front, 2, &size);
    while (movie.frames < due && movie.frames < MOV_MAX && !ferror(movie.f)) {
        avi_chunk("00dc", jpeg, size);
        if (movie.mic) {
            int16_t samples[MOV_SAMPLES] = {0};
            int n = snd_pcm_readi(movie.mic, samples, MOV_SAMPLES);
            if (n < 0 && n != -EAGAIN && snd_pcm_recover(movie.mic, n, 1) >= 0)
                snd_pcm_start(movie.mic);
            avi_chunk("01wb", samples, sizeof samples);
        }
        movie.frames++;
    }
    free(jpeg);
    if (movie.frames == MOV_MAX || ferror(movie.f))
        movie_stop();
}
