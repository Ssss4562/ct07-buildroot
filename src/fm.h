#pragma once
#include "../fm/protocol.h"

static struct fm_status radio_fm = {.freq = 959, .level = 2, .rssi = -120};
static int fm_list[FM_COUNT], fm_n, fm_slots[9], fm_ready, fm_failed;
static int fm_fd = -1;
enum { FM_OPTIONS = 1, FM_SLEEP, FM_STORE, FM_STATIONS, FM_FAVORITES };
static const int fm_minutes[] = {0, 5, 10, 15, 30, 45, 60, 90, 120};
static int fm_menu, fm_sel;
static int64_t fm_until, fm_note_end;
static const char *fm_note;
static void fm_notify(const char *msg) {
    fm_note = msg;
    fm_note_end = tick + 4000;
}
static int fm_rows(void) { return fm_menu == FM_STATIONS ? fm_n : 9; }
static void fm_menu_screen(void) {
    int n = fm_rows(), top = fm_sel > 5 ? fm_sel - 5 : 0;
    header(
        (const char *[]){"", tr("Функции"), tr("Таймер сна"), tr("Сохранить"), tr("Станции"), tr("Избранное")}[fm_menu],
        fm_sel + 1);
    const char *items[] = {fm_ready ? (radio_fm.speaker ? tr("Наушники") : tr("Динамик"))
                                    : (wired_headphones ? tr("Вкл. наушники") : tr("Вкл. динамик")),
                           radio_fm.recording ? tr("Завершить запись") : tr("Записать эфир"),
                           tr("Таймер сна"),
                           tr("Станции"),
                           tr("Автопоиск"),
                           tr("В избранное"),
                           tr("Избранное"),
                           fm_fd >= 0 ? tr("Выключить радио") : tr("Включить радио"),
                           tr("Мои записи")};
    for (int i = top; i < n && i < top + 6; i++) {
        int y = 53 + (i - top) * 39;
        char buf[96];
        if (fm_menu == FM_OPTIONS)
            snprintf(buf, sizeof buf, "%s", items[i]);
        else if (fm_menu == FM_SLEEP)
            snprintf(buf, sizeof buf, i ? tr("%d мин") : tr("Отключить"), fm_minutes[i]);
        else {
            int f = fm_menu == FM_STATIONS ? fm_list[i] : fm_slots[i];
            if (f)
                snprintf(buf, sizeof buf, tr("%d.   %d,%d МГц"), i + 1, f / 10, f % 10);
            else
                snprintf(buf, sizeof buf, tr("%d.   Пусто"), i + 1);
        }
        if (i == fm_sel)
            selection(3, y, 231, 38, 0);
        text(12, y + 25, width(1, buf) > 209 ? 0 : 1, i == fm_sel ? INK : WHITE, buf);
    }
    box(235, 52 + fm_sel * 233 / n, 3, 233 / n, WHITE, 220);
    soft(tr("Выбрать"), "OK", tr("Назад"));
}

static pid_t fm_pid;
static const char *fm_path = "/run/phone/.fm";
static void fm_store(void) {
    if (!real)
        return;
    char tmp[256];
    snprintf(tmp, sizeof tmp, "%s.new", fm_path);
    FILE *f = fopen(tmp, "w");
    if (!f)
        return;
    fprintf(f, "%d %d\n", radio_fm.freq, radio_fm.level);
    for (int i = 0; i < 9; i++)
        fprintf(f, "%d ", fm_slots[i]);
    fprintf(f, "\n%d\n", fm_n);
    for (int i = 0; i < fm_n; i++)
        fprintf(f, "%d\n", fm_list[i]);
    int ok = !ferror(f);
    if (!fclose(f) && ok && !rename(tmp, fm_path))
        return;
    unlink(tmp);
}
static void fm_load(void) {
    FILE *f = fopen(fm_path, "r");
    if (!f)
        return;
    int x, y;
    if (fscanf(f, "%d%d", &x, &y) == 2 && fm_valid(x) && y >= 1 && y <= 5) {
        radio_fm.freq = x;
        radio_fm.level = y;
        for (int i = 0; i < 9; i++)
            fm_slots[i] = fscanf(f, "%d", &x) == 1 && fm_valid(x) ? x : 0;
        fm_n = 0;
        if (fscanf(f, "%d", &y) == 1 && y > 0 && y <= FM_COUNT)
            while (fm_n < y && fscanf(f, "%d", &x) == 1 && fm_valid(x) &&
                   (!fm_n || x > fm_list[fm_n - 1]))
                fm_list[fm_n++] = x;
    }
    fclose(f);
}
static int fm_neighbor(int direction) {
    if (!fm_n)
        return direction > 0 ? FM_NEXT : FM_PREV;
    for (int i = 0; i < fm_n; i++) {
        int f = fm_list[direction > 0 ? i : fm_n - 1 - i];
        if ((f - radio_fm.freq) * direction > 0)
            return f;
    }
    return fm_list[direction > 0 ? 0 : fm_n - 1];
}
static void fm_stop(void) {
    if (fm_fd >= 0) {
        close(fm_fd);
        fm_fd = -1;
        if (fm_ready)
            fm_store();
    }
    fm_menu = fm_sel = 0;
    fm_until = 0;
    radio_fm.recording = radio_fm.saved = 0;
    fm_ready = radio_fm.seeking = radio_fm.missed = radio_fm.speaker = 0;
}
static int fm_timer(void) {
    if (fm_until && tick >= fm_until) {
        fm_stop();
        fm_notify(tr("Таймер сна"));
        return 1;
    }
    return 0;
}
static void fm_command(int cmd) {
    if (fm_fd >= 0 && send(fm_fd, &cmd, sizeof cmd, MSG_NOSIGNAL | MSG_DONTWAIT) == sizeof cmd) {
        if (cmd == FM_SCAN) {
            radio_fm.seeking = 2;
            radio_fm.scanned = radio_fm.count = 0;
        }
    }
}
static void fm_start(int scan) {
    if (!real || !physical_key || fm_pid || audio_pid || tone_pid)
        return;
    fm_note = NULL;
    int pair[2];
    fm_failed = 1;
    if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, pair))
        return;
    pid_t pid = fork();
    if (!pid) {
        char freq[12], vol[12];
        snprintf(freq, sizeof freq, "%d", radio_fm.freq);
        snprintf(vol, sizeof vol, "%d", radio_fm.level);
        close(pair[0]);
        if (dup2(pair[1], 3) < 0 || fcntl(3, F_SETFD, 0) < 0)
            _exit(1);
        for (int i = 4; i < 1024; i++)
            close(i);
        execl("/usr/share/ct07/fm/start", "start", freq, vol,
              wired_headphones ? "--wired" : "--speaker", (char *)0);
        _exit(1);
    }
    close(pair[1]);
    if (pid < 0) {
        close(pair[0]);
        return;
    }
    fm_failed = 0;
    fm_pid = pid;
    fm_fd = pair[0];
    if (scan)
        fm_command(FM_SCAN);
}
static int fm_receive(void) {
    struct fm_status s;
    int changed = 0;
    while (fm_fd >= 0 && recv(fm_fd, &s, sizeof s, MSG_TRUNC | MSG_DONTWAIT) == sizeof s) {
        if (!fm_valid(s.freq) || s.level < 1 || s.level > 5 || s.count < 0 || s.count > FM_COUNT ||
            s.scanned < 0 || s.scanned > FM_COUNT)
            continue;
        if (s.saved != radio_fm.saved && s.saved)
            fm_notify(s.saved > 0 ? tr("Запись в E:/Recordings") : tr("Ошибка записи"));
        radio_fm = s;
        fm_ready = changed = 1;
        if (!s.seeking && s.scanned == FM_COUNT && s.count) {
            fm_n = s.count;
            memcpy(fm_list, s.stations, fm_n * sizeof *fm_list);
            fm_store();
        }
    }
    return changed;
}
static void fm_screen(void) {
    if (fm_menu) {
        fm_menu_screen();
        return;
    }
    header(tr("FM-радио"), 0);
    unsigned accent = SE ? 0xbff24b : 0x62e6ff;
    char buf[96];
    int scan = radio_fm.seeking == 2, f = radio_fm.freq;
    if (scan && radio_fm.scanned)
        f = FM_LOW + radio_fm.scanned - 1;
    for (int y = 49; y < 290; y++)
        box(0, y, 240, 1, mix(0x173f5d, 0x040e1c, y - 45), 236);
    text(10, 70, 0, accent,
         scan               ? tr("АВТОПОИСК")
         : !fm_ready        ? "FM"
         : radio_fm.speaker ? tr("ДИНАМИК")
                            : tr("НАУШНИКИ"));
    if (fm_ready && !scan) {
        snprintf(buf, sizeof buf, "RSSI %d", radio_fm.rssi);
        right(230, 70, 0, WHITE, buf);
    }
    snprintf(buf, sizeof buf, "%d,%d", f / 10, f % 10);
    center(120, 119, 4, WHITE, buf);
    right(223, 117, 0, accent, tr("МГц"));
    box(9, 148, 222, 1, 0x95c6e0, 185);
    for (int i = -13; i <= 13; i++) {
        int v = f + i, x = 120 + 8 * i;
        if (!fm_valid(v))
            continue;
        int h = v % 5 ? 7 : 14;
        box(x, 148 - h, 1, h, 0xc0e2f6, 220);
        if (!(v % 10) && x >= 22 && x <= 218) {
            snprintf(buf, sizeof buf, "%d", v / 10);
            center(x, 165, 0, WHITE, buf);
        }
    }
    box(119, 127, 3, 28, accent, 255);
    if (scan) {
        snprintf(buf, sizeof buf, tr("%d%%   Найдено %d"), radio_fm.scanned * 100 / FM_COUNT,
                 radio_fm.count);
        center(120, 201, 1, WHITE, buf);
        box(18, 216, 204, 6, 0x426580, 220);
        box(18, 216, 204 * radio_fm.scanned / FM_COUNT, 6, accent, 255);
        center(120, 260, 0, WHITE, tr("0  Остановить поиск"));
        soft("", tr("Стоп"), tr("Назад"));
        return;
    }
    int preset = 0, index = 0;
    for (int i = 0; i < 9; i++)
        if (fm_slots[i] == f)
            preset = i + 1;
    for (int i = 0; i < fm_n; i++)
        if (fm_list[i] == f)
            index = i + 1;
    if (fm_note && tick < fm_note_end)
        snprintf(buf, sizeof buf, "%s", fm_note);
    else if (radio_fm.missed)
        copy_text(buf, sizeof buf, tr("Станций нет"));
    else if (radio_fm.seeking)
        copy_text(buf, sizeof buf, tr("Поиск..."));
    else if (fm_failed)
        copy_text(buf, sizeof buf, tr("Ошибка FM"));
    else if (fm_fd >= 0 && !fm_ready)
        copy_text(buf, sizeof buf, tr("Запуск..."));
    else if (fm_fd < 0)
        copy_text(buf, sizeof buf, wired_headphones ? tr("ОК  наушники") : tr("ОК  динамик"));
    else if (index)
        snprintf(buf, sizeof buf, tr("Станция %d из %d"), index, fm_n);
    else if (fm_n)
        snprintf(buf, sizeof buf, tr("В памяти %d"), fm_n);
    else
        copy_text(buf, sizeof buf, tr("0  Автопоиск"));
    center(120, 190, width(1, buf) > 224 ? 0 : 1, accent, buf);
    for (int i = 0; i < 9; i++) {
        int x = 13 + 24 * i;
        box(x, 200, 21, 21, preset == i + 1 ? accent : 0x5189ab, fm_slots[i] ? 255 : 85);
        buf[0] = '1' + i;
        buf[1] = 0;
        center(x + 10, 216, 0, preset == i + 1 ? INK : WHITE, buf);
    }
    snprintf(buf, sizeof buf, tr("←  0,1 МГц  →      ↑ Звук %d ↓"), radio_fm.level);
    center(120, 242, 0, WHITE, buf);
    if (radio_fm.recording) {
        snprintf(buf, sizeof buf, "REC %02d:%02d", radio_fm.seconds / 60, radio_fm.seconds % 60);
        text(12, 269, 0, 0xff9785, buf);
    }
    if (fm_until) {
        int remain = (int)((fm_until - tick + 999) / 1000);
        snprintf(buf, sizeof buf, tr("Сон %02d:%02d"), remain / 60, remain % 60);
        right(228, 269, 0, accent, buf);
    }
    if (!radio_fm.recording && !fm_until)
        center(120, 269, 0, WHITE,
               !wired_headphones ? tr("Без провода приём слабее") : tr("* #  Станции     0  Поиск"));
    soft(tr("Функции"), fm_fd >= 0 ? tr("Выкл.") : tr("Вкл."), fm_fd >= 0 ? tr("Сверн.") : tr("Назад"));
}
