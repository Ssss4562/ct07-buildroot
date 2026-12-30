static int clock_tick(void) {
    time_t wall = time(NULL);
    struct tm tm;
    localtime_r(&wall, &tm);
    int day_id = tm.tm_year * 366 + tm.tm_yday;
    int due = 0;
    if (alarm_enabled && last_alarm != day_id && tm.tm_hour * 60 + tm.tm_min == alarm_time) {
        last_alarm = day_id;
        due = 1;
    }
    if (timer_end && tick >= timer_end) {
        timer_end = 0;
        due = 2;
    }
    if (alarm_again && tick >= alarm_again) {
        alarm_again = 0;
        due = 1;
    }
    if (due) {
        js_interrupt();
        if (fm_fd >= 0) fm_stop();
        alerting = due;
        alert_until = tick + 60000;
        alert_next = 0;
    }
    if (!alerting)
        return 0;
    if (tick >= alert_until) {
        alerting = 0;
        if (!phone_state)
            tone_stop();
        return 1;
    }
    if (phone_state || page == SMS_WAIT)
        return 0;
    if (sleeping || dim) {
        sleeping = dim = 0;
        led(brightness);
    }
    last_input = tick;
    if (tick >= alert_next) {
        vibrate(420);
        if (!audio_pid && !tone_pid && !fm_pid)
            tone(ringtone, 0);
        alert_next = tick + 1800;
    }
    return 1;
}
static void clock_key(char k, int d) {
    int alarm = page == ALARM_SET;
    if (k == 'e') {
        home();
        return;
    }
    if (k == 'r') {
        back();
        return;
    }
    if (k == 'l') {
        if (alarm) {
            alarm_again = 0;
            alarm_enabled = 0;
            save();
        } else
            timer_end = 0;
        back();
        return;
    }
    if (d >= 0 && (alarm || !timer_end)) {
        if (time_digits == 4)
            time_digits = 0;
        if ((time_digits == 0 && alarm && d > 2) ||
            (time_digits == 1 && alarm && typed_time[0] == '2' && d > 3) ||
            (time_digits == 2 && d > 5))
            return;
        typed_time[time_digits++] = k;
    } else if (k == 'o') {
        if (time_digits && time_digits != 4)
            return;
        int value = alarm ? alarm_time : 300;
        if (time_digits)
            value = ((typed_time[0] - '0') * 10 + typed_time[1] - '0') * 60 +
                    (typed_time[2] - '0') * 10 + typed_time[3] - '0';
        if (alarm) {
            alarm_time = value;
            alarm_enabled = 1;
            alarm_again = 0;
            last_alarm = -1;
            save();
        } else if (!timer_end && value)
            timer_end = tick + value * 1000LL;
        back();
    }
}
static void volume_key(char k, int delta) {
    if (delta) {
        if (level + delta >= 1 && level + delta <= 5)
            level += delta;
        if (real) media_volume(level);
        save();
        tone(2, 1);
    }
    if (k == 'l')
        tone(ringtone, 1);
    if (k == 'o' || k == 'r' || k == 'e') {
        tone_stop();
        if (k == 'e')
            home();
        else
            back();
    }
}
