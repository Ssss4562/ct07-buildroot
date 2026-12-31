#include "../modem/control.h"
static int phone_state, muted, problem, pdp;
static int64_t call_started, ring_at, call_pending, digit_until;
static char last_digit;
static char caller[20], outgoing[20];
static int call_type, selected_sim, voice_sim = 1;
static int operation_socket(char action, const char *num, int slot) {
    if (!physical_key || !real)
        return -1;
    struct operation op = {.expiry = now() + 4500, .action = action, .slot = slot};
    if (num)
        snprintf(op.number, sizeof op.number, "%s", num);
    struct sockaddr_un a = {.sun_family = AF_UNIX, .sun_path = CONTROL_PATH};
    int s = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (s < 0)
        return -1;
    int ok =
        !connect(s, (void *)&a, sizeof a) && send(s, &op, sizeof op, MSG_NOSIGNAL) == sizeof op;
    if (ok)
        return s;
    close(s);
    return -1;
}
static int operate(char action, const char *num) {
    int s = operation_socket(action, num, action == 'd' ? selected_sim + 1 : action == 'v' ? voice_sim : 0);
    if (s < 0)
        return 0;
    close(s);
    return 1;
}
static void draw_sim_choice(void) {
    header(emergency_number(outgoing) ? tr("Экстренный вызов") : tr("Выбор SIM"), 0);
    center(120, 81, width(2, outgoing) > 225 ? 1 : 2, WHITE, outgoing);
    const char *name = contact_name(outgoing);
    if (name != outgoing)
        center(120, 106, width(1, name) > 210 ? 0 : 1, WHITE, name);
    for (int i = 0; i < 2; i++) {
        int y = 124 + i * 54;
        int chosen = i == selected_sim;
        if (chosen)
            selection(5, y, 230, 48, 0);
        const struct sim_slot *slot = &slots[i];
        unsigned c = chosen ? INK : WHITE;
        text(14, y + 30, width(1, slot->label) > 175 ? 0 : 1, c, slot->label);
        for (int j = 0; j < 5; j++) {
            int h = 3 + j * 3;
            box(201 + 4 * j, y + 31 - h, 3, h, c, j < slot->bars ? 255 : 65);
        }
    }
    center(120, 264, 1, WHITE, call_pending ? tr("Набор номера…") :
           (slots[selected_sim].online || emergency_number(outgoing)) ? tr("Зелёная кнопка") : tr("Нет сети"));
    soft("", "", tr("Назад"));
}
static void draw_call(void) {
    if (!phone_state) {
        draw_sim_choice();
        return;
    }
    char b[80];
    const char *labels[] = {tr("Позвонить?"), tr("Разговор"),       tr("Удержание"),   tr("Набор номера"),
                            tr("Вызов"),      tr("Входящий вызов"), tr("Второй вызов")};
    header(labels[phone_state], 0);
    icon(15, 120, 85, 54);
    center(120, 130, 0, WHITE, slots[voice_sim - 1].label);
    const char *who = phone_state ? caller : outgoing;
    center(120, 156, width(2, who) > 220 ? 1 : 2, WHITE, *who ? who : tr("Номер скрыт"));
    const char *label = contact_name(who);
    if (*who && label != who)
        center(120, 182, width(1, label) > 214 ? 0 : 1, WHITE, label);
    if (phone_state == ACTIVE) {
        long t = (tick - call_started) / 1000;
        snprintf(b, sizeof b, "%02ld:%02ld", t / 60, t % 60);
        center(120, 212, 3, WHITE, b);
        if (tick < digit_until) {
            if (last_digit)
                snprintf(b, sizeof b, "DTMF   %c", last_digit);
            else
                copy_text(b, sizeof b, tr("Модем занят"));
            center(120, 271, 2, WHITE, b);
        } else {
            last_digit = 0;
            center(120, 271, 0, WHITE, tr("0-9   *   #     Тоновый набор"));
        }
    }
    center(120, 239, 1, WHITE,
           problem                   ? tr("Ошибка звука")
           : phone_state == INCOMING && wired_headphones == JACK_HEADSET ? tr("Удержать: ответ")
           : phone_state == INCOMING ? tr("Зелёная: ответ")
           : !phone_state            ? tr("Зелёная кнопка")
           : muted                   ? tr("Микрофон выкл.")
           : wired_headphones == JACK_HEADSET && phone_state == ACTIVE ? tr("Удержать: отбой")
           : wired_headphones == JACK_HEADPHONES ? tr("Наушники")
                                     : "");
    soft(phone_state == ACTIVE                     ? (muted ? tr("Вкл.") : tr("Без зв."))
         : phone_state == INCOMING && !ring_silent ? tr("Тихо")
                                                   : "",
         "", phone_state ? tr("Отбой") : tr("Назад"));
}
static void draw_data(void) {
    header(tr("Мобильная сеть"), 0);
    selection(4, 70, 232, 185, 0);
    center(120, 102, 2, INK, "Tele2");
    center(120, 127, 1, INK, "internet.t2.ru");
    char b[96];
    snprintf(b, sizeof b, tr("Ошибка модема %d"), -pdp);
    const char *status = pdp == 1       ? tr("Данные включены")
                         : pdp == 2     ? tr("Подключение…")
                         : pdp == -3080 ? tr("Запрет оператора")
                         : pdp == -1    ? tr("Нет домашней сети")
                         : pdp == -2    ? tr("Нужна SIM Tele2")
                         : pdp == -3    ? tr("Нет регистрации")
                         : pdp < 0      ? b
                                        : tr("Данные отключены");
    center(120, 164, width(1, status) > 212 ? 0 : 1, INK, status);
    if (pdp == -3080)
        center(120, 193, 1, INK, "t2.ru/dostup");
    center(120, 230, 0, INK, pdp == 1 && wifi ? tr("Приоритет Wi-Fi") : tr("Трафик по тарифу SIM"));
    soft("", pdp == 2 ? "" : pdp == 1 ? tr("Откл.") : pdp < 0 ? tr("Повтор") : tr("Вкл."), tr("Назад"));
}
