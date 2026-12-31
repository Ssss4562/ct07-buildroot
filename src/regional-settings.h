#pragma once
static char preference_rows[4][96];
static void language_items(void) {
    title = page == UI_LANGUAGE ? tr("Язык меню") : tr("Язык ввода");
    if (page == INPUT_LANGUAGE)
        labels[count++] = tr("Как в меню");
    for (int i = 0; i < LANG_COUNT; i++)
        labels[count++] = language_names[i];
}
static void language_select(void) {
    if (page == UI_LANGUAGE) {
        ui_language = sel;
        cellular();
        clock_labels_refresh();
    } else
        input_language = sel - 1;
    save();
    back();
}
static void keyboard_items(void) {
    title = tr("Клавиатура");
    snprintf(preference_rows[0], 96, tr("Ввод: %s"), language_names[keyboard_language()]);
    snprintf(preference_rows[1], 96, tr("Пауза: %d мс"), tap_ms[tap_speed]);
    labels[count++] = preference_rows[0];
    labels[count++] = preference_rows[1];
    labels[count++] = tr("Подсветка клавиш");
    labels[count++] = tr("Автоблокировка");
    labels[count++] = menu_sound && !profile_muted() ? tr("Звук меню вкл.") : tr("Звук меню выкл.");
}
static void keyboard_choice_items(void) {
    title = page == KEY_DELAY ? tr("Пауза ввода") : tr("Автоблокировка");
    for (int i = 0; i < 4; i++) {
        if (page == KEY_DELAY)
            snprintf(preference_rows[i], 96, tr("%d мс"), tap_ms[i]);
        else if (i)
            snprintf(preference_rows[i], 96, tr("%d с"), lock_intervals[i]);
        else
            copy_text(preference_rows[i], 96, tr("Выкл."));
        labels[count++] = preference_rows[i];
    }
}
static void keyboard_choice_select(void) {
    if (page == KEY_DELAY)
        tap_speed = sel;
    else
        lock_seconds = lock_intervals[sel];
    save();
    back();
}
static void toggle_menu_sound(void) {
    if (profile_muted())
        info(tr("Звук отключён профилем"));
    else {
        menu_sound = !menu_sound;
        save();
    }
}
static void keyboard_select(void) {
    switch (sel) {
    case 0:
        go(INPUT_LANGUAGE);
        sel = input_language + 1;
        break;
    case 1:
        go(KEY_DELAY);
        sel = tap_speed;
        break;
    case 2:
        go(KEYPAD_LIGHT);
        sel = keypad_mode;
        break;
    case 3:
        go(KEY_LOCK_DELAY);
        for (int i = 0; i < 4; i++)
            if (lock_seconds == lock_intervals[i])
                sel = i;
        break;
    case 4:
        toggle_menu_sound();
        break;
    }
}

static struct {
    int value[3], field, digits;
} civil;
static void date_items(void) {
    title = tr("Дата и время");
    clock_labels_refresh();
    snprintf(preference_rows[0], 96, tr("Время   %s"), clocktext);
    snprintf(preference_rows[1], 96, tr("Дата   %s"), datetext);
    labels[count++] = preference_rows[0];
    labels[count++] = preference_rows[1];
    labels[count++] = manual_clock ? tr("Автовремя: выкл.") : tr("Автовремя: вкл.");
}
static void date_select(void) {
    if (sel == 2) {
        if (real && (!physical_key || !DEVICE_OTA))
            return;
        if (real && !(manual_clock ? start_sync() : pause_sync())) {
            info(tr("Ошибка синхронизации"));
            return;
        }
        manual_clock = !manual_clock;
        if (!manual_clock)
            sim_offset = 0;
        save();
        return;
    }
    clock_labels_refresh();
    memset(&civil, 0, sizeof civil);
    if (sel == 0) {
        civil.value[0] = today.tm_hour;
        civil.value[1] = today.tm_min;
        go(TIME_EDIT);
    } else {
        civil.value[0] = today.tm_mday;
        civil.value[1] = today.tm_mon + 1;
        civil.value[2] = today.tm_year + 1900;
        go(DATE_EDIT);
    }
}
static void date_screen(void) {
    int date = page == DATE_EDIT;
    header(date ? tr("Дата") : tr("Время"), 0);
    center(120, 96, 1, WHITE, date ? tr("ДД.ММ.ГГГГ") : tr("ЧЧ:ММ"));
    for (int i = 0; i < 2 + date; i++) {
        int x = date ? (int[]){37, 98, 178}[i] : 85 + 70 * i;
        int w = i == 2 ? 88 : 51;
        char buf[16];
        snprintf(buf, sizeof buf, i == 2 ? "%04d" : "%02d", civil.value[i]);
        if (civil.field == i) {
            selection(x - w / 2, 115, w, 52, 0);
            if (civil.digits) {
                int n = (i == 2 ? 4 : 2) - civil.digits;
                memmove(buf, buf + n, civil.digits);
                memset(buf + civil.digits, '_', n);
            }
        }
        center(x, 151, 4, i == civil.field ? INK : WHITE, buf);
        if (i < 1 + date)
            center(x + (date ? 31 : 35), 151, 3, WHITE, date ? "." : ":");
    }
    center(120, 201, 1, WHITE, tr("← →  Поле    ↑ ↓  Значение"));
    if (!manual_clock)
        center(120, 242, 0, WHITE, tr("Сохранение отключит NTP"));
    soft("", tr("Сохр."), tr("Назад"));
}
static int civil_time(time_t current, int date, const int value[3], time_t *result) {
    struct tm tm;
    if (!localtime_r(&current, &tm))
        return 0;
    if (date) {
        // The CT07 RTC driver resets dates beyond January 2038.
        if (value[2] < 1970 || value[2] > 2037)
            return 0;
        tm.tm_mday = value[0];
        tm.tm_mon = value[1] - 1;
        tm.tm_year = value[2] - 1900;
    } else {
        tm.tm_hour = value[0];
        tm.tm_min = value[1];
        tm.tm_sec = 0;
    }
    tm.tm_isdst = -1;
    struct tm requested = tm;
    time_t t = mktime(&tm);
    if (t < 0 || tm.tm_year != requested.tm_year || tm.tm_mon != requested.tm_mon ||
        tm.tm_mday != requested.tm_mday || tm.tm_hour != requested.tm_hour ||
        tm.tm_min != requested.tm_min)
        return 0;
    *result = t;
    return 1;
}
static void apply_civil_time(void) {
    if (real && (!physical_key || !DEVICE_OTA))
        return;
    if (civil.digits) {
        info(tr("Допишите цифры"));
        return;
    }
    time_t t;
    if (!civil_time(clock_now(), page == DATE_EDIT, civil.value, &t)) {
        info(page == DATE_EDIT ? tr("Проверьте дату\nГод 1970-2037") : tr("Проверьте время"));
        return;
    }
    int rtc = 1;
    if (real) {
        if (!pause_sync()) {
            info(tr("Ошибка синхронизации"));
            return;
        }
        if (clock_settime(CLOCK_REALTIME, &(struct timespec){.tv_sec = t})) {
            if (!manual_clock)
                start_sync();
            info(tr("Ошибка установки времени"));
            return;
        }
        rtc = write_rtc(t);
    } else
        sim_offset = t - time(NULL);
    manual_clock = 1;
    clock_labels_refresh();
    save();
    back();
    if (!rtc)
        info(tr("Часы изменены\nОшибка записи RTC"));
}
static void date_key(char k) {
    int date = page == DATE_EDIT, n = 2 + date, i = civil.field;
    int *v = &civil.value[i];
    if (k == 'e') {
        home();
        return;
    }
    if (k == 'r') {
        back();
        return;
    }
    if (k == 'o') {
        apply_civil_time();
        return;
    }
    if (k == 'L' || k == 'R') {
        if (civil.digits) {
            info(tr("Допишите цифры"));
            return;
        }
        civil.field = (i + n + (k == 'R' ? 1 : -1)) % n;
    } else if (k == 'U' || k == 'D') {
        int min = date ? (i == 2 ? 1970 : 1) : 0;
        int max = date ? (int[]){31, 12, 2037}[i] : i ? 59 : 23;
        *v += k == 'U' ? 1 : -1;
        *v = *v < min ? max : *v > max ? min : *v;
        civil.digits = 0;
    } else if (k >= '0' && k <= '9') {
        *v = (civil.digits ? *v * 10 : 0) + (k - '0');
        if (++civil.digits == (i == 2 ? 4 : 2)) {
            civil.digits = 0;
            civil.field = (i + 1) % n;
        }
    }
}
