static void call_keys(char k) {
    if (!physical_key)
        return;
    if (phone_state == INCOMING && strchr("lger", k)) {
        ring_silent = 1;
        tone_stop();
        vibrate(0);
    }
    if (phone_state == ACTIVE && k && strchr("0123456789*#", k)) {
        char digit[2] = {k, 0};
        last_digit = operate('v', digit) ? k : 0;
        digit_until = tick + 1100;
        return;
    }
    if (k == 'e' || k == 'r')
        operate('h', NULL);
    else if (k == 'g' && phone_state == INCOMING)
        operate('a', NULL);
    else if (k == 'l' && phone_state == ACTIVE)
        operate('m', NULL);
    else if (k == 'U' || k == 'D')
        operate(k == 'U' ? '+' : '-', NULL);
}
static void check_call(void) {
    if (!real)
        return;
    pdp = readnum("/run/data", 0);
    FILE *f = fopen("/run/call", "r");
    if (!f)
        return;
    long long ts;
    int st, fail, slot = 1;
    char name[20] = "";
    int n =
        fscanf(f, "%d %lld %d %d %d %d\n%19[+0123456789]", &st, &ts, &muted, &fail, &problem, &slot, name);
    fclose(f);
    if (n < 6 || st < 0 || st > WAITING || slot < 1 || slot > 2)
        return;
    if (st != phone_state || slot != voice_sim || ts != call_started) {
        digit_until = 0;
        last_digit = 0;
    }
    voice_sim = slot;
    if (st != phone_state && (st || phone_state == INCOMING)) {
        tone_stop();
        vibrate(0);
        ring_silent = 0;
        ring_next = 0;
    }
    if (st || phone_state || call_pending) {
        if (st) {
            js_interrupt();
            if (fm_fd >= 0) fm_stop();
            if (!phone_state) {
                call_type = st == INCOMING ? 0 : 2;
                ring_at = 0;
            }
            if (st == ACTIVE && call_type == 0)
                call_type = 1;
            if (sleeping || dim) {
                sleeping = dim = 0;
                led(brightness);
            }
            booting = 0;
            last_input = tick;
            if (audio_pid && !busy_audio_stop) {
                busy_audio_stop = 1;
                kill(audio_pid, SIGINT);
            }
            if (st == INCOMING && !ring_silent) {
                if (tick >= ring_at) {
                    vibrate(450);
                    ring_at = tick + 1700;
                }
                if (!tone_pid && !audio_pid && !fm_pid && !js_pid && tick >= ring_next) {
                    tone(ringtone, 0);
                    ring_next = tick + 2000;
                }
            }
            if (page == DIAL_CONFIRM)
                back();
            call_pending = 0;
            call_started = ts;
            if (*name || !phone_state)
                copy_text(caller, sizeof caller, name);
        } else if (phone_state || tick > call_pending || fail) {
            if (phone_state || *caller) {
                remember_call(call_type, caller);
                save();
            }
            *caller = 0;
            if (page == DIAL_CONFIRM)
                back();
            if (page == NUMBER || page == CARD || (page == HOME && call_type!=0) || page == LOG)
                info(fail             ? tr("Ошибка вызова")
                     : call_type == 0 ? tr("Пропущенный вызов")
                                      : tr("Вызов завершён"));
            call_pending = 0;
            last_input = tick;
        }
        phone_state = st;
    }
}
