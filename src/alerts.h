#pragma once
#include <sys/statvfs.h>
static int menu_sound=1;
static int profile, level = 3, ringtone, sms_tone = 2, vibration = 1;
static int lock_seconds = 30, screen_time = 45, alarm_time = 420, alarm_enabled, alerting;
static int64_t timer_end, alarm_again, alert_until, alert_next, ring_next;
static int ring_silent, last_alarm = -1, time_digits;
static char typed_time[5], sound_rows[8][80], alarm_label[64], timer_label[64];
static const char *profiles[] = {"Обычный", "Вибрация", "Без звука", "Улица", "Встреча", "Мой профиль"};
enum { PROFILE_COUNT=sizeof profiles/sizeof profiles[0] };
struct sound_set {int gain,ring,sms,vib,click;};
static struct sound_set sounds[PROFILE_COUNT]={
    {3,0,2,1,1},{3,0,2,1,0},{3,0,2,0,0},{5,1,1,1,1},{1,2,2,1,0},{3,0,2,1,1}
};
static int profile_muted(void){return profile==1 || profile==2;}
static void profile_store(void){
    sounds[profile]=(struct sound_set){level,ringtone,sms_tone,vibration,menu_sound};
}
static void profile_set(int index){
    profile_store();
    struct sound_set a=sounds[index];
    profile=index;level=a.gain;ringtone=a.ring;sms_tone=a.sms;
    vibration=a.vib;menu_sound=a.click;
    if(real)media_volume(level);
}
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
    if (!real || (duration && (profile == 2 || (profile != 1 && !vibration))))
        return;
    FILE *f = fopen("/sys/class/timed_output/vibrator/enable", "w");
    if (f) {
        fprintf(f, "%d\n", duration);
        fclose(f);
    }
}
static void tone(int which, int preview) {
    if (!real || (!preview && profile_muted()) || which < 0 || which > 4)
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
    profile_store();
    for(int i=0;i<PROFILE_COUNT;i++){
        struct sound_set a=sounds[i];
        fprintf(f,"P\t%d %d %d %d %d %d\n",i,a.gain,a.ring,a.sms,a.vib,a.click);
    }
    fprintf(f, "A\t%d %d %d %d %d %d %d %d %d %d\n", profile, level, ringtone, sms_tone, vibration,
            background, screen_time, lock_seconds, alarm_time, alarm_enabled);
}
static void profile_load(const char *b){
    int i; struct sound_set a;
    if(sscanf(b,"%d%d%d%d%d%d",&i,&a.gain,&a.ring,&a.sms,&a.vib,&a.click)==6 &&
       (unsigned)i<PROFILE_COUNT && a.gain>=1 && a.gain<=5 && (unsigned)a.ring<4 &&
       (unsigned)a.sms<4 && (unsigned)a.vib<2 && (unsigned)a.click<2)sounds[i]=a;
}
static void alert_load(const char *b) {
    int p, l, r, s, v, w, t, k, m, a;
    if (sscanf(b, "%d%d%d%d%d%d%d%d%d%d", &p, &l, &r, &s, &v, &w, &t, &k, &m, &a) == 10 &&
        (unsigned)p < PROFILE_COUNT && l >= 1 && l <= 5 && (unsigned)r < 4 && (unsigned)s < 4 &&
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
    snprintf(sound_rows[0], 80, tr("Профиль: %s"), tr(profiles[profile]));
    snprintf(sound_rows[1], 80, tr("Звонок: %s"), tr(melodies[ringtone]));
    snprintf(sound_rows[2], 80, "SMS: %s", tr(melodies[sms_tone]));
    snprintf(sound_rows[3], 80, tr("Громкость: %d из 5"), level);
    snprintf(sound_rows[4], 80, tr("Вибрация: %s"), (profile==1 || (profile!=2 && vibration)) ? tr("вкл.") : tr("выкл."));
}
static void clock_labels(void) {
    snprintf(alarm_label, sizeof alarm_label, tr("Будильник %02d:%02d%s"), alarm_time / 60,
             alarm_time % 60, alarm_enabled ? " +" : "");
    if (timer_end > tick) {
        long left = (timer_end - tick + 999) / 1000;
        snprintf(timer_label, sizeof timer_label, tr("Таймер  %02ld:%02ld"), left / 60, left % 60);
    } else
        copy_text(timer_label, sizeof timer_label, tr("Таймер"));
}
static void clock_screen(void) {
    int alarm = page == ALARM_SET;
    header(alarm ? tr("Будильник") : tr("Таймер"), 0);
    selection(5, 69, 230, 167, 0);
    char digits[8], b[32];
    int value =
        alarm ? alarm_time : (timer_end > tick ? (int)((timer_end - tick + 999) / 1000) : 300);
    snprintf(digits, sizeof digits, "%02d%02d", value / 60 % 100, value % 60);
    if (time_digits) {
        copy_text(digits, sizeof digits, "----");
        memcpy(digits, typed_time, time_digits);
    }
    snprintf(b, sizeof b, "%c%c:%c%c", digits[0], digits[1], digits[2], digits[3]);
    center(120, 105, 1, INK, alarm ? tr("Ежедневно") : tr("Минуты и секунды"));
    center(120, 157, 4, INK, b);
    center(120, 203, 1, INK, alarm ? tr("Введите ЧЧММ") : timer_end ? tr("Идёт отсчёт") : tr("Введите ММСС"));
    soft(alarm && alarm_enabled ? tr("Выкл.")
         : !alarm && timer_end  ? tr("Стоп")
                                : "",
         alarm       ? tr("Вкл.")
         : timer_end ? tr("ОК")
                     : tr("Старт"),
         tr("Назад"));
}
static void volume_screen(void) {
    header(tr("Громкость"), 0);
    char b[20];
    snprintf(b, sizeof b, "%d / 5", level);
    center(120, 112, 4, WHITE, b);
    for (int i = 0; i < 5; i++) {
        box(21 + i * 40, 185 - i * 12, 32, 22 + i * 12, INK, 155);
        if (i < level)
            box(22 + i * 40, 186 - i * 12, 30, 20 + i * 12, SE ? 0x87edff : WHITE, 255);
    }
    center(120, 252, 1, WHITE, tr("←  Тише     Громче  →"));
    soft(tr("Слушать"), tr("Готово"), tr("Назад"));
}
static void alert_screen(void) {
    header(alerting == 1 ? tr("Будильник") : tr("Таймер"), 0);
    selection(5, 69, 230, 157, 0);
    center(120, 133, 4, INK, clocktext);
    center(120, 177, 1, INK, alerting == 1 ? tr("Пора вставать") : tr("Время вышло"));
    soft(tr("+5 мин"), tr("Стоп"), tr("Стоп"));
}
