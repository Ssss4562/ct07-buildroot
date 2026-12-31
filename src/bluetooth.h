static int bt_job, bt_saved[20];
static int bt_files;
static char bt_out[128][1080];
static unsigned bt_size;
static char bt_transfer[256], bt_peer[32];
static char bt_msg[96], bt_names[20][96];
static int bt_scanning, bt_pair, bt_confirm, bt_visible, bt_count, bt_online, bt_audio;
static void bt_poll(void) {
    int fd = open("/run/bt-key", O_NONBLOCK | O_WRONLY | O_CLOEXEC);
    bt_online = fd >= 0;
    if (fd >= 0)
        close(fd);
    bt_job = 0;
    bt_audio = bt_count = bt_ready = bt_scanning = bt_pair = bt_confirm = bt_visible = 0;
    copy_text(bt_msg, sizeof bt_msg, tr("Выключен"));
    FILE *f = bt_online ? fopen("/run/bt", "r") : NULL;
    if (f) {
        char line[128];
        if (fgets(line, sizeof line, f))
            sscanf(line, "%d%d%d%d%d%d%d%u", &bt_ready, &bt_scanning, &bt_pair, &bt_confirm,
                   &bt_visible, &bt_audio, &bt_job, &bt_size);
        if (fgets(bt_msg, sizeof bt_msg, f))
            bt_msg[strcspn(bt_msg, "\r\n")] = 0;
        if (fgets(bt_transfer, sizeof bt_transfer, f))
            bt_transfer[strcspn(bt_transfer, "\r\n")] = 0;
        if (fgets(bt_peer, sizeof bt_peer, f))
            bt_peer[strcspn(bt_peer, "\r\n")] = 0;
        while (bt_count < 20 && fgets(line, sizeof line, f)) {
            line[strcspn(line, "\r\n")] = 0;
            if (!*line)
                continue;
            bt_saved[bt_count] = line[0] == '1';
            snprintf(bt_names[bt_count++], 96, "%.95s", line + 1);
        }
        fclose(f);
    }
    if (page == BLUETOOTH && sel >= (bt_audio ? 2 : bt_ready ? bt_count + 4 : 1))
        sel = 0;
}
static int bt_send(unsigned char c) {
    if (!physical_key || !real)
        return 0;
    int fd = open("/run/bt-key", O_NONBLOCK | O_WRONLY | O_CLOEXEC);
    if (fd < 0)
        return 0;
    int ok = write(fd, &c, 1) == 1;
    close(fd);
    return ok;
}
static int bt_sending(void) { return bt_files && depth > 0 && stack[depth - 1][0] == FILES; }
static void bt_panel(void) {
    header("Bluetooth", 0);
    if (bt_job) {
        selection(3, 57, 234, 217, 0);
        center(120, 84, 1, INK, bt_msg);
        center(120, 108, 0, INK, bt_peer);
        wrap(bt_transfer, 134, 0, 207, 199, INK);
        char bytes[36];
        snprintf(bytes, sizeof bytes, tr("%u байт"), bt_size);
        center(120, 250, 1, INK, bytes);
        if (bt_job == 2)
            center(120, 224, 0, INK, tr("Все до разъединения"));
        soft(bt_job == 2 ? tr("Все") : "", bt_job == 2 ? tr("Принять") : "", tr("Отмена"));
        return;
    }
    if (bt_confirm || page == BT_PAIR) {
        selection(4, 64, 232, 193, 0);
        int idx = depth ? stack[depth - 1][1] - 4 : -1;
        int sendfile = idx >= 0 && idx < bt_count && bt_saved[idx] && bt_files && depth >= 2 &&
                       stack[depth - 2][0] == FILES;
        center(120, 99, 1, INK,
               bt_confirm ? bt_msg
               : sendfile ? (bt_files > 1 ? tr("Отправить файлы?") : tr("Отправить файл?"))
                          : tr("Подключить?"));
        if (bt_confirm) {
            center(120, 125, 0, INK, bt_peer);
            center(120, 157, 1, INK, tr("Код совпадает?"));
            center(120, 189, 0, INK, tr("Сверь на двух устройствах"));
        } else if (idx >= 0 && idx < bt_count) {
            wrap(bt_names[idx], 132, 1, 211, 172, INK);
            if (sendfile) {
                char label[48];
                snprintf(label, sizeof label, tr("Выбрано файлов: %d"), bt_files);
                wrap(bt_files > 1 ? label : strrchr(bt_out[0], '/') + 1, 193, 0, 211, 242, INK);
            }
        }
        soft(bt_confirm || sendfile ? "" : tr("Аудио"),
             bt_confirm ? tr("Да")
             : sendfile ? tr("Отпр.")
                        : tr("Связать"),
             tr("Нет"));
        return;
    }
    const char *status = bt_sending() && !bt_scanning && !bt_pair ? tr("Выберите получателя") : bt_msg;
    center(120, 70, width(1, status) > 224 ? 0 : 1, WHITE, status);
    int count = bt_audio ? 2 : bt_ready ? bt_count + 4 : 1;
    int top = sel > 4 ? sel - 4 : 0;
    for (int i = top; i < count && i < top + 5; i++) {
        int y = 81 + (i - top) * 41;
        const char *label = i == 0   ? (bt_online ? tr("Выключить") : tr("Включить"))
                            : i == 1 ? (bt_audio ? tr("Отключить аудио") : tr("Искать устройства"))
                            : i == 2 ? (bt_visible ? tr("Скрыть телефон") : tr("Видимость на 1 мин"))
                            : i == 3 ? tr("Мои наушники")
                                     : bt_names[i - 4];
        if (sel == i)
            selection(3, y, 234, 39, 0);
        int saved = i >= 4 && bt_saved[i - 4];
        if (saved)
            text(8, y + 25, 1, i == sel ? INK : WHITE, "+");
        text(saved ? 24 : 11, y + 25, width(1, label) > 208 ? 0 : 1, i == sel ? INK : WHITE, label);
    }
    soft("", sel >= 4 ? tr("Открыть") : tr("Выбрать"), tr("Назад"));
}
