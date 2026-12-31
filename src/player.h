#include "../player/protocol.h"
#include <sys/socket.h>
#include <sys/prctl.h>

#define CT07_PLAYER "/ct07-system/ct07-player/ct07-play"
static int requested_track = -1;
static int winamp, repeat_mode, shuffle_on;
static struct {
    int dir, count, index, recordings, row[128];
    char name[128][256];
} queue = {.dir = -1};
static int play_fd = -1, player_ready, frame_w, frame_h;
static struct play_status progress;
static uint16_t player_pixels[240 * 320];
static char track[256];
static int64_t show_controls;

static int receive_player(void) {
    static struct play_frame msg;
    int n = recv(play_fd, &msg, sizeof msg, MSG_DONTWAIT | MSG_TRUNC);
    int w = msg.status.width, h = msg.status.height;
    if (n < (int)sizeof progress || w < 0 || w > W || h < 0 || h > H ||
        n != (int)sizeof progress + 2 * w * h || msg.status.elapsed < 0 || msg.status.length < 0)
        return 0;
    int changed = !player_ready || progress.paused != msg.status.paused ||
                  progress.elapsed / 1000 != msg.status.elapsed / 1000 ||
                  progress.seek_failed != msg.status.seek_failed;
    player_ready = 1;
    progress = msg.status;
    if (w && h) {
        frame_w = w;
        frame_h = h;
        memcpy(player_pixels, msg.rgb, 2 * w * h);
        changed = 1;
    }
    return changed;
}

static void player_time(char *s, size_t size, int value) {
    int t = value / 1000;
    if (t >= 3600)
        snprintf(s, size, "%d:%02d:%02d", t / 3600, t / 60 % 60, t % 60);
    else
        snprintf(s, size, "%02d:%02d", t / 60, t % 60);
}
static int draw_cover(int left, int top, int side) {
    if (progress.video || frame_w != COVER_SIDE || frame_h != COVER_SIDE) return 0;
    box(left-1, top-1, side+2, side+2, WHITE, 130);
    for (int y = 0; y < side; y++)
        for (int x = 0; x < side; x++) {
            unsigned c = player_pixels[(y*COVER_SIDE/side)*COVER_SIDE + x*COVER_SIDE/side];
            unsigned rgb = ((c & 0xf800) << 8) | ((c & 0x07e0) << 5) | ((c & 31) << 3);
            fb[top+y][left+x] = rgb | ((rgb >> 5) & 0x070007) | ((rgb >> 6) & 0x300);
        }
    return 1;
}
static void player_screen(void) {
    if (progress.video) {
        memset(fb, 0, sizeof fb);
        for (int y = 0; y < frame_h; y++)
            for (int x = 0; x < frame_w; x++) {
                unsigned c = player_pixels[y * frame_w + x];
                unsigned rgb = ((c & 0xf800) << 8) | ((c & 0x07e0) << 5) | ((c & 31) << 3);
                fb[(H - frame_h) / 2 + y][(W - frame_w) / 2 + x] =
                    rgb | ((rgb >> 5) & 0x070007) | ((rgb >> 6) & 0x300);
            }
        if (frame_w && !progress.paused && tick > show_controls)
            return;
        box(0, 0, W, 29, 0x030916, 202);
        center(120, 20, 1, WHITE, track);
        box(0, 216, W, 74, 0x030916, 215);
    } else {
        header(tr("Музыка"), 0);
        if (!draw_cover(72, 53, COVER_SIDE)) icon(4, 120, 105, 64);
        center(120, 174, 1, WHITE, track);
        center(120, 204, 2, WHITE,
               !player_ready     ? tr("Открытие…")
               : progress.paused ? tr("Пауза")
                                 : tr("Воспроизведение"));
        box(0, 216, W, 74, 0x030916, 138);
    }
    char left[24], total[24], volume[32];
    player_time(left, sizeof left, progress.elapsed);
    if (progress.length)
        player_time(total, sizeof total, progress.length);
    else
        copy_text(total, sizeof total, "--:--");
    text(12, 237, 1, WHITE, left);
    right(228, 237, 1, WHITE, total);
    snprintf(volume, sizeof volume, !access("/run/bt-pcm", F_OK) ? "BT %d/5" : wired_headphones ? tr("Наушн. %d/5") : tr("Звук %d/5"), level);
    center(120, 237, 0, 0xd6edff, volume);
    int fill = progress.length ? (int)(216LL * progress.elapsed / progress.length) : 0;
    if (fill > 216)
        fill = 216;
    unsigned accent = SE ? 0xb7ec50 : 0x50dbff;
    box(12, 247, 216, 5, 0xa7c8df, 115);
    box(12, 247, fill, 5, accent, 255);
    box(10 + fill, 244, 5, 11, WHITE, 255);
    if (progress.seek_failed)
        center(120, 278, 1, WHITE, tr("Нет перемотки"));
    else {
        text(9, 277, 0, WHITE, tr("* Пред."));
        center(120, 277, 0, WHITE, tr("← 10 с →"));
        right(231, 277, 0, WHITE, tr("След. #"));
    }
    if (progress.video && !SE && !nth_v3())
        for (int j = 0; j < 30; j++)
            box(0, 290 + j, W, 1, mix(0x9fe5fd, 0xf4faff, j * 8), 255);
    soft(tr("Стоп"), progress.paused ? tr("Пуск") : tr("Пауза"), progress.video ? tr("Назад") : tr("Сверн."));
}
// Use the directory captured for this queue, even after the file browser moves.
static int cover_file(const char *track_name) {
    if (!track_name || queue.dir < 0) return -1;
    const char *ext = strrchr(track_name, '.');
    const char *names[] = {".jpg", ".jpeg", ".png", "cover.jpg", "cover.png",
                           "folder.jpg", "folder.png", "Cover.jpg", "Folder.jpg",
                           "Cover.png", "Folder.png", "cover.jpeg", "folder.jpeg"};
    for (size_t i = 0; i < sizeof names/sizeof *names; i++) {
        char candidate[264];
        if (i < 3 && !ext) continue;
        if (i < 3) snprintf(candidate, sizeof candidate, "%.*s%s", (int)(ext-track_name), track_name, names[i]);
        else copy_text(candidate, sizeof candidate, names[i]);
        int fd = openat(queue.dir, candidate, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
        if (fd < 0) continue;
        struct stat st;
        if (!fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_size > 0 && st.st_size <= (6 << 20)) {
            if (fd > 4) return fd;
            int copy = fcntl(fd, F_DUPFD_CLOEXEC, 5);
            close(fd);
            return copy;
        }
        close(fd);
    }
    return -1;
}
static int spawn_player_art(int fd, int gain, int *control, const char *name) {
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, pair))
        return -1;
    int size = 200000;
    setsockopt(pair[1], SOL_SOCKET, SO_SNDBUF, &size, sizeof size);
    pid_t p = fork();
    if (!p) {
        int art = cover_file(name);
        if (prctl(PR_SET_PDEATHSIG, SIGTERM) || getppid() == 1 || dup2(pair[1], 0) < 0 ||
            dup2(fd, 3) < 0 || fcntl(3, F_SETFD, 0))
            _exit(4);
        if (art >= 0 && dup2(art, 4) < 0) art = -1;
        for (int i = art >= 0 ? 5 : 4; i < 4096; i++)
            close(i);
        char volume[] = {'0' + gain, 0};
        execl(CT07_PLAYER, "ct07-play", volume, art >= 0 ? "--art" : NULL, (char *)0);
        _exit(4);
    }
    close(pair[1]);
    if (p < 0) {
        close(pair[0]);
        return -1;
    }
    *control = pair[0];
    return p;
}
static int spawn_player(int fd, int gain, int *control) {
    return spawn_player_art(fd, gain, control, NULL);
}
static int player_start(int fd, const char *name, int video) {
    int p = spawn_player_art(fd, level, &play_fd, video ? NULL : name);
    if (p < 0) return -1;
    player_ready = frame_w = frame_h = 0;
    progress = (struct play_status){.video = video};
    show_controls = tick + 3000;
    snprintf(track, sizeof track, "%s", name);
    char *end = strrchr(track, '.');
    if (end)
        *end = 0;
    end = track + strlen(track);
    char *original_end = end;
    while (width(1, track) > 214 && end > track) {
        do {
            --end;
        } while (end > track && (*end & 0xc0) == 0x80);
        *end = 0;
    }
    if (end < original_end && end - track <= (int)sizeof track - 4)
        copy_text(end, sizeof track - (size_t)(end - track), "…");
    return p;
}
