static void sms_begin(const char *text) {
    char tmp[330];
    if (sms_pdu("0000000", text, tmp) < 0) {
        info(tr("Введите от 1 до 70\nсимволов для SMS."));
        return;
    }
    memset(&message, 0, sizeof message);
    snprintf(message.text, sizeof message.text, "%s", text);
    copy_text(message.number, sizeof message.number, prefill);
    go(SMS_TO);
}
static void sms_start(void) {
    cellular();
    if (!slots[0].online) {
        info(tr("Нет сотовой сети"));
        return;
    }
    int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    struct sockaddr_un addr = {.sun_family = AF_UNIX, .sun_path = SMS_PATH};
    message.expires = now() + 15000;
    if (fd < 0 || connect(fd, (void *)&addr, sizeof addr) ||
        send(fd, &message, sizeof message, MSG_NOSIGNAL) != sizeof message) {
        if (fd >= 0)
            close(fd);
        info(tr("Модем недоступен"));
        return;
    }
    sms_fd = fd;
    page = SMS_WAIT;
    sms_deadline = now() + 81000;
}
static void sms_check(void) {
    char code;
    int n = recv(sms_fd, &code, 1, MSG_DONTWAIT);
    if (n < 0 && (errno == EAGAIN || errno == EINTR) && tick < sms_deadline)
        return;
    if (n != 1)
        code = SMS_UNKNOWN;
    close(sms_fd);
    sms_fd = -1;
    back();
    back();
    if (code == SMS_ACCEPTED) {
        back();
        info(tr("SMS принято сетью.\nДоставка не проверена."));
    } else if (code == SMS_UNKNOWN)
        info(tr("Статус SMS неизвестен.\nВозможна отправка.\nПроверьте у адресата."));
    else
        info(code == SMS_OFFLINE ? tr("Нет сотовой сети") : tr("SMS не отправлено"));
    memset(&message, 0, sizeof message);
}
static void sms_input(char k) {
    if (page == SMS_WAIT)
        return;
    if (k == 'e') {
        home();
        return;
    }
    if (page == SMS_CONFIRM) {
        if (k == 'r')
            back();
        else if (k == 'g' && physical_key && real && tick < sms_deadline)
            sms_start();
        return;
    }
    size_t n = strlen(message.number);
    if (k == 'r') {
        if (n)
            message.number[n - 1] = 0;
        else
            back();
    } else if (k == '*' && !n)
        copy_text(message.number, sizeof message.number, "+");
    else if (k >= '0' && k <= '9' && n < 15 + (size_t)(message.number[0] == '+')) {
        message.number[n] = k;
        message.number[n + 1] = 0;
    } else if (k == 'o') {
        if (!sms_number(message.number)) {
            info(tr("Введите номер\nот 7 до 15 цифр."));
            return;
        }
        sms_deadline = tick + 30000;
        go(SMS_CONFIRM);
    }
}
