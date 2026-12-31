#include <jpeglib.h>
#include "../camera/capture/frame.h"
static struct camera_frame *cam_shared;
static unsigned char still[FRAME_BYTES];
static unsigned cam_seq;
static int cam_front, cam_switching, cam_saved;
static pid_t cam_pid, shutter_pid;
static int64_t cam_tick, shot_tick;

static unsigned clamp_cam(int c) {
    return c < 0 ? 0u : c > 255 ? 255u : (unsigned)c;
}
// NV21 landscape, rotated to 480 x 640. Mirror only the front viewfinder.
static unsigned camera_pixel(int x, int y, int front, int mirror) {
    int u = front ? 639 - y : y, v = front && !mirror ? x : 479 - x;
    int chroma = 640 * 480 + v / 2 * 640 + (u & ~1);
    int l = (still[v * 640 + u] - 16) * 298 + 128;
    int cr = still[chroma] - 128, cb = still[chroma + 1] - 128;
    return (clamp_cam((l + 409 * cr) >> 8) << 16) |
           (clamp_cam((l - 100 * cb - 208 * cr) >> 8) << 8) |
           clamp_cam((l + 516 * cb) >> 8);
}
static unsigned char *camera_jpeg(int front, int scale, unsigned long *size) {
    struct jpeg_compress_struct j = {0};
    struct jpeg_error_mgr errors;
    unsigned char *jpeg = NULL;
    *size = 0;
    j.err = jpeg_std_error(&errors);
    jpeg_create_compress(&j);
    jpeg_mem_dest(&j, &jpeg, size);
    j.image_width = 480/scale;
    j.image_height = 640/scale;
    j.input_components = 3;
    j.in_color_space = JCS_RGB;
    jpeg_set_defaults(&j);
    jpeg_set_quality(&j, scale==1 ? 92 : 79, TRUE);
    jpeg_start_compress(&j, TRUE);
    while (j.next_scanline < j.image_height) {
        unsigned char buf[480 * 3], *row = buf;
        for (int x = 0; x < 480/scale; x++) {
            unsigned c = camera_pixel(x*scale, j.next_scanline*scale, front, 0);
            buf[3*x] = c >> 16;
            buf[3*x+1] = c >> 8;
            buf[3*x+2] = c;
        }
        jpeg_write_scanlines(&j, &row, 1);
    }
    jpeg_finish_compress(&j);
    jpeg_destroy_compress(&j);
    return jpeg;
}
#include "video.h"
static int encode_still(int dir, int front) {
    unsigned long size;
    unsigned char *jpeg=camera_jpeg(front,1,&size);
    char stamp[40], name[80];
    time_t t = time(NULL);
    strftime(stamp, sizeof stamp, "IMG_%Y%m%d_%H%M%S", localtime(&t));
    int fd = -1;
    for (int n = 0; n < 100; n++) {
        snprintf(name, sizeof name, "%s_%02d.jpg", stamp, n);
        fd = openat(dir, name, O_CREAT|O_EXCL|O_WRONLY|O_NOFOLLOW|O_CLOEXEC, 0600);
        if (fd >= 0 || errno != EEXIST) break;
    }
    int ok = 0;
    if (fd >= 0) {
        unsigned long pos = 0;
        while (pos < size) {
            ssize_t n = write(fd, jpeg + pos, size - pos);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) break;
            pos += n;
        }
        ok = pos == size && !fsync(fd);
        if (close(fd)) ok = 0;
        if (!ok) unlinkat(dir, name, 0);
        else fsync(dir);
    }
    free(jpeg);
    return ok;
}
static void shutter(void) {
    if (!cam_seq || shutter_pid || cam_switching) return;
    pid_t pid = fork();
    if (!pid) {
        alarm(5);
        const char *photos = "/run/phone/Pictures";
        if (!access("/run/internal-ready", F_OK)) {
            photos = "/run/internal/Pictures";
            if (mkdir(photos, 0700) && errno != EEXIST) _exit(1);
        } else if (access("/run/persistent", F_OK) && !access("/run/card-ready", F_OK)) {
            photos = "/run/card/Pictures";
            if (mkdir(photos, 0700) && errno != EEXIST) _exit(1);
        }
        int dir = open(photos, O_DIRECTORY|O_NOFOLLOW|O_RDONLY);
        _exit(dir < 0 || !encode_still(dir, cam_front));
    }
    shutter_pid = pid > 0 ? pid : 0;
    cam_saved = pid < 0 ? -1 : 0;
    shot_tick = tick;
}
static int camera_begin(int front) {
    if (cam_pid || cam_shared) return 0;
    char path[] = "/run/viewfinder.XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0) return 0;
    unlink(path);
    if (ftruncate(fd, sizeof *cam_shared)) { close(fd); return 0; }
    struct camera_frame *shared = mmap(NULL, sizeof *shared, PROT_READ|PROT_WRITE, MAP_SHARED, fd, 0);
    if (shared == MAP_FAILED) { close(fd); return 0; }
    pid_t pid = fork();
    if (!pid) {
        if (dup2(fd, STDIN_FILENO) < 0) _exit(2);
        if (fd != STDIN_FILENO) close(fd);
        int log = open("/run/viewfinder.log", O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW, 0600);
        if (log < 0) _exit(3);
        dup2(log, STDOUT_FILENO);
        dup2(log, STDERR_FILENO);
        for (int n=3; n<256; n++) close(n);
        execl("/usr/bin/ct07-camera", "ct07-camera", front ? "1" : "0", (char *)NULL);
        _exit(4);
    }
    close(fd);
    if (pid < 0) { munmap(shared, sizeof *shared); return 0; }
    cam_shared = shared;
    cam_pid = pid;
    cam_tick = tick;
    cam_front = front;
    cam_seq = cam_switching = cam_saved = 0;
    return 1;
}
static void camera_end(void) {
    movie_stop();
    if (cam_shared) {
        store_counter(&cam_shared->stop, 1);
        munmap(cam_shared, sizeof *cam_shared);
        cam_shared = NULL;
    }
    cam_seq = 0;
    explicit_bzero(still, sizeof still);
}
static int next_frame(void) {
    if (!cam_shared) return 0;
    unsigned seq = load_counter(&cam_shared->sequence);
    if ((seq & 1) || seq < 10 || seq == cam_seq) return 0;
    static unsigned char temp[FRAME_BYTES];
    memcpy(temp, cam_shared->nv21, sizeof temp);
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    int valid = load_counter(&cam_shared->sequence) == seq;
    if (valid) {
        memcpy(still, temp, sizeof still);
        cam_seq = seq;
        cam_tick = tick;
    }
    explicit_bzero(temp, sizeof temp);
    return valid;
}
static void viewfinder(void) {
    box(0, 0, W, 290, 0x020912, 255);
    if (cam_seq) {
        for (int y=0; y<290; y++)
            for (int x=0; x<218; x++)
                fb[y][x+11] = camera_pixel(x*480/218, y*640/290, cam_front, 1);
        if (shutter_pid && tick-shot_tick < 160)
            box(11, 0, 218, 290, WHITE, 120);
    } else {
        center(120, 146, 2, WHITE, cam_switching ? tr("Смена камеры…") : tr("Запуск камеры…"));
    }
    box(11, 0, 218, 24, 0, 155);
    if(qr_mode()){
        center(120,18,1,WHITE,tr("QR подписки"));
        soft("",cam_seq?tr("Считать"):"",tr("Назад"));
        return;
    }
    text(18, 18, 1, WHITE, cam_front ? tr("Фронтальная") : tr("Основная"));
    if (movie.f) {
        char status[32];
        int sec = movie.frames / MOV_FPS;
        snprintf(status, sizeof status, "%s %02d:%02d", movie.mic ? "REC" : tr("БЕЗ ЗВ."), sec/60, sec%60);
        box(113, 1, 115, 22, 0xbc152b, 230);
        right(222, 18, 1, WHITE, status);
    } else right(222, 18, 1, WHITE, video_mode ? tr("0: Фото") : tr("0: Видео"));
    if (cam_saved && tick-shot_tick < 1300) {
        box(14, 255, 212, 30, 0, 195);
        center(120, 276, 1, WHITE, cam_saved>0 ? tr("Сохранено") : tr("Ошибка записи"));
    }
    soft(movie.f ? "" : tr("Смена"), movie.f ? tr("Стоп") : !cam_seq ? "" :
         video_mode ? tr("Запись") : tr("Снять"), tr("Назад"));
}
