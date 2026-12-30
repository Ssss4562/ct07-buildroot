static char bt_msg[96], bt_names[20][96];
static int bt_ready, bt_scanning, bt_pair, bt_confirm, bt_visible, bt_count, bt_online, bt_audio;
static void bt_poll(void) {
    int fd = open("/run/bt-key", O_NONBLOCK | O_WRONLY | O_CLOEXEC);
    bt_online = fd >= 0;
    if (fd >= 0)
        close(fd);
    bt_audio = bt_count = bt_ready = bt_scanning = bt_pair = bt_confirm = bt_visible = 0;
    strcpy(bt_msg, "Выключен");
    FILE *f = bt_online ? fopen("/run/bt", "r") : NULL;
    if (f) {
        char line[128];
        if (fgets(line, sizeof line, f))
            sscanf(line, "%d%d%d%d%d%d", &bt_ready, &bt_scanning, &bt_pair, &bt_confirm,
                   &bt_visible, &bt_audio);
        if (fgets(bt_msg, sizeof bt_msg, f))
            bt_msg[strcspn(bt_msg, "\r\n")] = 0;
        while (bt_count < 20 && fgets(bt_names[bt_count], sizeof bt_names[0], f)) {
            char *s = bt_names[bt_count++];
            s[strcspn(s, "\r\n")] = 0;
        }
        fclose(f);
    }
    if (page == BLUETOOTH && sel >= (bt_audio ? 2 : bt_ready ? bt_count + 4 : 1))
        sel = 0;
}
static void bt_send(char c) {
    if (!physical_key || !real)
        return;
    int fd = open("/run/bt-key", O_NONBLOCK | O_WRONLY | O_CLOEXEC);
    if (fd >= 0) {
        write(fd, &c, 1);
        close(fd);
    }
}
static void bt_panel(void) {
    header("Bluetooth", 0);
    if (bt_confirm || page == BT_PAIR) {
        selection(4, 64, 232, 193, 0);
        center(120, 105, 2, INK, bt_confirm ? bt_msg : "Подключить?");
        if (bt_confirm) {
            center(120, 150, 1, INK, "Код совпадает?");
            center(120, 189, 0, INK, "Сверь на двух устройствах");
        } else if (depth && stack[depth - 1][1] >= 4)
            wrap(bt_names[stack[depth - 1][1] - 4], 148, 1, 211, 217, INK);
        soft(bt_confirm ? "" : "Связать", bt_confirm ? "Да" : "Аудио", "Нет");
        return;
    }
    center(120, 70, width(1, bt_msg) > 224 ? 0 : 1, WHITE, bt_msg);
    int count = bt_audio ? 2 : bt_ready ? bt_count + 4 : 1;
    int top = sel > 4 ? sel - 4 : 0;
    for (int i = top; i < count && i < top + 5; i++) {
        int y = 81 + (i - top) * 41;
        const char *label = i == 0   ? (bt_online ? "Выключить" : "Включить")
                            : i == 1 ? (bt_audio ? "Отключить аудио" : "Искать устройства")
                            : i == 2 ? (bt_visible ? "Скрыть телефон" : "Видимость на 1 мин")
                            : i == 3 ? "Мои наушники"
                                     : bt_names[i - 4];
        if (sel == i)
            selection(3, y, 234, 39, 0);
        text(11, y + 25, width(1, label) > 216 ? 0 : 1, i == sel ? INK : WHITE, label);
    }
    soft("", sel >= 4 ? "Открыть" : "Выбрать", "Назад");
}
