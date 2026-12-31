#pragma once
#include <sys/statvfs.h>
static int menu_sound=1;
static int profile, level = 3, ringtone, sms_tone = 2, vibration = 1;
static int lock_seconds = 30, screen_time = 45, alarm_time = 420, alarm_enabled, alerting;
static int64_t timer_end, alarm_again, alert_until, alert_next, ring_next;
static int ring_silent, last_alarm = -1, time_digits;
static char typed_time[5], sound_rows[8][80], alarm_label[64], timer_label[64];
static const char *profiles[] = {"Обычный", "Вибрация", "Без звука"};
static const char *melodies[] = {"Искра", "Трель", "Капля", "Мой MP3"};
static const char *clips[] = {"/usr/share/ct07/Spark.mp3", "/usr/share/ct07/Trill.mp3",
                              "/usr/share/ct07/Drop.mp3", "/run/phone/.ring.mp3", "/run/phone/.sms.mp3"};
static const char *backgrounds[] = {"Океан", "Лагуна", "Сирень", "Северное сияние"};
static pid_t tone_pid;
static void tone_stop(void) {
    if (tone_pid > 0) {
        kill(tone_pid, SIGTERM);
        while (waitpid(tone_pid, NULL, 0) < 0 && errno == EINTR) {
        }
        tone_pid = 0;
    }
}
static void vibrate(int duration) {
    if (!real || (duration && (profile == 2 || (!profile && !vibration))))
        return;
    FILE *f = fopen("/sys/class/timed_output/vibrator/enable", "w");
    if (f) {
        fprintf(f, "%d\n", duration);
        fclose(f);
    }
}
static void tone(int which, int preview) {
    if (!real || (!preview && profile) || which < 0 || which > 4)
        return;
    tone_stop();
    if (which >= 3 && access(clips[which], R_OK))
        which = which == 4 ? 2 : 0;
    pid_t p = fork();
    if (!p) {
        char gain[2] = {'0' + level, 0};
        execl("/usr/bin/chime", "chime", gain, clips[which], (char *)0);
        _exit(127);
    }
    if (p > 0)
        tone_pid = p;
}
static void alert_save(FILE *f) {
    fprintf(f, "A\t%d %d %d %d %d %d %d %d %d %d\n", profile, level, ringtone, sms_tone, vibration,
            background, screen_time, lock_seconds, alarm_time, alarm_enabled);
}
static void alert_load(const char *b) {
    int p, l, r, s, v, w, t, k, m, a;
    if (sscanf(b, "%d%d%d%d%d%d%d%d%d%d", &p, &l, &r, &s, &v, &w, &t, &k, &m, &a) == 10 &&
        (unsigned)p < 3 && l >= 1 && l <= 5 && (unsigned)r < 4 && (unsigned)s < 4 &&
        (unsigned)v < 2 && w >= -1 && w <= 4 && t >= 15 && t <= 120 && (unsigned)k <= 120 &&
        (unsigned)m < 1440 && (unsigned)a < 2) {
        profile = p;
        level = l;
        ringtone = r;
        sms_tone = s;
        vibration = v;
        background = w;
        screen_time = t;
        lock_seconds = k;
        alarm_time = m;
        alarm_enabled = a;
    }
}
static void sound_labels(void) {
    snprintf(sound_rows[0], 80, "Профиль: %s", profiles[profile]);
    snprintf(sound_rows[1], 80, "Звонок: %s", melodies[ringtone]);
    snprintf(sound_rows[2], 80, "SMS: %s", melodies[sms_tone]);
    snprintf(sound_rows[3], 80, "Громкость: %d из 5", level);
    snprintf(sound_rows[4], 80, "Вибрация: %s", vibration ? "вкл." : "выкл.");
}
static void clock_labels(void) {
    snprintf(alarm_label, sizeof alarm_label, "Будильник %02d:%02d%s", alarm_time / 60,
             alarm_time % 60, alarm_enabled ? " +" : "");
    if (timer_end > tick) {
        long left = (timer_end - tick + 999) / 1000;
        snprintf(timer_label, sizeof timer_label, "Таймер  %02ld:%02ld", left / 60, left % 60);
    } else
        strcpy(timer_label, "Таймер");
}
static void clock_screen(void) {
    int alarm = page == ALARM_SET;
    header(alarm ? "Будильник" : "Таймер", 0);
    selection(5, 69, 230, 167, 0);
    char digits[8], b[32];
    int value =
        alarm ? alarm_time : (timer_end > tick ? (int)((timer_end - tick + 999) / 1000) : 300);
    snprintf(digits, sizeof digits, "%02d%02d", value / 60 % 100, value % 60);
    if (time_digits) {
        strcpy(digits, "----");
        memcpy(digits, typed_time, time_digits);
    }
    snprintf(b, sizeof b, "%c%c:%c%c", digits[0], digits[1], digits[2], digits[3]);
    center(120, 105, 1, INK, alarm ? "Ежедневно" : "Минуты и секунды");
    center(120, 157, 4, INK, b);
    center(120, 203, 1, INK, alarm ? "Введите ЧЧММ" : timer_end ? "Идёт отсчёт" : "Введите ММСС");
    soft(alarm && alarm_enabled ? "Выкл."
         : !alarm && timer_end  ? "Стоп"
                                : "",
         alarm       ? "Вкл."
         : timer_end ? "ОК"
                     : "Старт",
         "Назад");
}
static void volume_screen(void) {
    header("Громкость", 0);
    char b[20];
    snprintf(b, sizeof b, "%d / 5", level);
    center(120, 112, 4, WHITE, b);
    for (int i = 0; i < 5; i++) {
        box(21 + i * 40, 185 - i * 12, 32, 22 + i * 12, INK, 155);
        if (i < level)
            box(22 + i * 40, 186 - i * 12, 30, 20 + i * 12, SE ? 0x87edff : WHITE, 255);
    }
    center(120, 252, 1, WHITE, "←  Тише     Громче  →");
    soft("Слушать", "Готово", "Назад");
}
static void alert_screen(void) {
    header(alerting == 1 ? "Будильник" : "Таймер", 0);
    selection(5, 69, 230, 157, 0);
    center(120, 133, 4, INK, clocktext);
    center(120, 177, 1, INK, alerting == 1 ? "Пора вставать" : "Время вышло");
    soft("+5 мин", "Стоп", "Стоп");
}
