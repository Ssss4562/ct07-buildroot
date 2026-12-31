#pragma once
#include <math.h>
#include <sys/socket.h>
#include "../gps/sample.h"

static struct gps_sample position;
static pid_t gps_pid;
static int gps_fd = -1, gps_stopping, gps_retry;
static int64_t gps_start_time, gps_last, gps_retry_at, gps_stop_time;
static const char *gps_message;

static void gps_clear(void) {
    explicit_bzero(&position, sizeof position);
    gps_last = 0;
    if (gps_fd >= 0)
        close(gps_fd);
    gps_fd = -1;
}
static void gps_stop(void) {
    gps_retry_at = 0;
    if (gps_pid && !gps_stopping) {
        gps_stopping = 1;
        gps_stop_time = tick;
        kill(gps_pid, SIGTERM);
    }
    gps_clear();
}
static void gps_start(int retry) {
    if (gps_pid || !real)
        return;
    gps_clear();
    gps_retry = retry;
    gps_stopping = 0;
    gps_retry_at = 0;
    gps_start_time = tick;
    gps_message = tr("Ошибка запуска");
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0, pair))
        return;
    pid_t pid = fork();
    if (!pid) {
        int null = open("/dev/null", O_RDWR);
        if (null < 0 || dup2(null, 0) < 0 || dup2(null, 2) < 0 || dup2(pair[1], 1) < 0)
            _exit(1);
        for (int fd = 3; fd < 256; fd++)
            close(fd);
        execl("/usr/lib/ct07-gps/run", "run", (char *)NULL);
        _exit(1);
    }
    close(pair[1]);
    if (pid < 0) {
        close(pair[0]);
        return;
    }
    gps_fd = pair[0];
    gps_pid = pid;
    gps_message = NULL;
}
static void gps_done(int status) {
    gps_pid = 0;
    gps_clear();
    if (!gps_stopping && page == GPS_PANEL) {
        int code = WIFEXITED(status) ? WEXITSTATUS(status) : 1;
        if (code == 6 && !gps_retry)
            gps_retry_at = tick + 1200;
        gps_message = code == 2   ? tr("Нет драйвера WMT")
                      : code == 3 ? tr("GPS занят")
                      : code == 4 ? tr("Нет прошивки GPS")
                      : code == 5 ? tr("Нет калибровки")
                      : code == 6 ? tr("Нет ответа GPS")
                                  : tr("Ошибка GPS");
    }
    gps_stopping = 0;
}
static int gps_fix_ok(const struct gps_sample *s) {
    return s->valid && s->used >= 4 && s->epochs && isfinite(s->lat) && isfinite(s->lon) &&
           s->lat >= -90 && s->lat <= 90 && s->lon >= -180 && s->lon <= 180 && isfinite(s->alt) &&
           isfinite(s->hdop) && s->hdop > 0;
}
static int gps_poll(void) {
    if (gps_stopping) {
        if (gps_pid && tick - gps_stop_time > 4500)
            kill(gps_pid, SIGKILL);
        return 0;
    }
    if (!gps_pid && !gps_retry_at)
        return 0;
    if (page != GPS_PANEL || phone_state || alerting || tick - last_input >= 600000) {
        gps_stop();
        gps_message = tr("Приём остановлен");
        return 1;
    }
    if (gps_retry_at) {
        if (tick >= gps_retry_at)
            gps_start(1);
        return 1;
    }
    struct gps_sample s;
    while (recv(gps_fd, &s, sizeof s, MSG_TRUNC | MSG_DONTWAIT) == sizeof s) {
        if (!s.epochs || s.epochs == position.epochs)
            continue;
        if (!gps_fix_ok(&s)) {
            s.valid = s.used = 0;
            s.lat = s.lon = s.alt = s.hdop = 0;
        }
        position = s;
        gps_last = tick;
    }
    if (gps_last && tick - gps_last > 3400)
        position.valid = 0;
    if (tick - (gps_last ? gps_last : gps_start_time) > 12000) {
        gps_stop();
        gps_message = tr("Нет данных GPS");
    }
    return 1;
}
static void gps_screen(void) {
    char b[96];
    header("GPS", 0);
    int fresh = gps_last && tick - gps_last <= 3400;
    const char *status = gps_stopping     ? tr("Остановка…")
                         : gps_retry_at   ? tr("Повторный запуск…")
                         : !gps_pid       ? (gps_message ? gps_message : tr("GPS выключен"))
                         : !gps_last      ? tr("Запуск GPS…")
                         : !fresh         ? tr("Жду данные…")
                         : position.valid ? tr("Позиция найдена")
                                          : tr("Поиск спутников");
    center(120, 74, 2, WHITE, status);
    selection(5, 89, 230, 177, 0);
    if (!gps_pid || gps_stopping) {
        for (int r = 15; r <= 44; r += 14)
            for (int y = -r; y <= r; y++)
                for (int x = -r; x <= r; x++)
                    if (abs(x * x + y * y - r * r) < r + 4)
                        dot(120 + x, 146 + y, INK, 145);
        box(119, 95, 2, 102, INK, 180);
        box(69, 145, 102, 2, INK, 180);
        box(116, 142, 8, 8, 0x189265, 255);
        center(120, 222, 1, INK, tr("Для первого поиска"));
        center(120, 245, 1, INK, tr("выйдите на улицу"));
    } else {
        for (int i = 0; i < 12; i++) {
            int h = fresh ? position.strength[i] * 42 / 50 : 0;
            if (h > 42)
                h = 42;
            box(14 + i * 18, 100, 13, 42, INK, 27);
            box(14 + i * 18, 142 - h, 13, h, h > 25 ? 0x008455 : 0x155baa, 255);
        }
        snprintf(b, sizeof b, tr("Каналы %d    В расчёте %d"), fresh ? position.channels : 0,
                 fresh ? position.used : 0);
        center(120, 164, 1, INK, b);
        if (fresh && position.valid) {
            snprintf(b, sizeof b, tr("Широта  %.6f"), position.lat);
            center(120, 194, 1, INK, b);
            snprintf(b, sizeof b, tr("Долгота  %.6f"), position.lon);
            center(120, 220, 1, INK, b);
            snprintf(b, sizeof b, tr("%.0f м   HDOP %.1f"), position.alt, position.hdop);
            center(120, 248, 1, INK, b);
        } else {
            int sec = (tick - gps_start_time) / 1000;
            snprintf(b, sizeof b, "%02d:%02d", sec / 60, sec % 60);
            center(120, 200, 2, INK, b);
            center(120, 227, 1, INK, tr("Координат пока нет"));
            center(120, 248, 0, INK, tr("Нужен открытый обзор неба"));
        }
    }
    if (gps_pid)
        center(120, 283, 0, WHITE, tr("Выход отключает GPS"));
    soft("", gps_stopping ? "" : gps_pid || gps_retry_at ? tr("Стоп") : tr("Пуск"), tr("Назад"));
}

static void gps_key(char k) {
    if (k == 'r' || k == 'e') {
        gps_stop();
        if (k == 'e') home();
        else back();
    } else if (k == 'o' && physical_key && real && !gps_stopping) {
        if (gps_pid || gps_retry_at) {
            gps_stop();
            gps_message = NULL;
        } else gps_start(0);
    }
}
