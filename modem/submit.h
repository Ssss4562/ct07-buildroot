#include "sms.h"
static int listener(const char *path) {
    int server = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (server < 0)
        return -1;
    struct sockaddr_un addr = {.sun_family = AF_UNIX};
    snprintf(addr.sun_path, sizeof addr.sun_path, "%s", path);
    unlink(path);
    if (bind(server, (void *)&addr, sizeof addr) || listen(server, 1)) {
        close(server);
        return -1;
    }
    return server;
}
static char submit(int fd, const struct sms_request *req) {
    char b[4096], pdu[330], cmd[32];
    if (!memchr(req->number, 0, sizeof req->number) || !memchr(req->text, 0, sizeof req->text))
        return SMS_FAILED;
    int size = sms_pdu(req->number, req->text, pdu);
    if (size < 0)
        return SMS_FAILED;
    if (at(fd, "AT+CREG?\r", b, sizeof b, 2000))
        return SMS_OFFLINE;
    int r = 0;
    char *s = strstr(b, "+CREG:");
    if (!s || sscanf(s, "+CREG: %*d,%d", &r) != 1 || (r != 1 && r != 5))
        return SMS_OFFLINE;
    if (at(fd, "AT+CMGF=0\r", b, sizeof b, 2000))
        return SMS_FAILED;
    snprintf(cmd, sizeof cmd, "AT+CMGS=%d\r", size);
    if (at_prompt(fd, cmd, b, sizeof b, 5000)) {
        (void)write(fd, "\033", 1);
        return SMS_FAILED;
    }
    if (req->expires < monotonic_ms()) {
        (void)write(fd, "\033", 1);
        return SMS_FAILED;
    }
    // Only Ctrl-Z submits. No automatic retries after an ambiguous response.
    strcat(pdu, "\032");
    int result = at(fd, pdu, b, sizeof b, 65000);
    if (result < 0) {
        (void)write(fd, "\033", 1);
        return SMS_UNKNOWN;
    }
    if (result > 0)
        return SMS_FAILED;
    return strstr(b, "+CMGS:") ? SMS_ACCEPTED : SMS_UNKNOWN;
}
static void sms_handle(int server, int modem) {
    int c = accept4(server, NULL, NULL, SOCK_CLOEXEC | SOCK_NONBLOCK);
    if (c < 0)
        return;
    struct pollfd p = {c, POLLIN, 0};
    struct sms_request req;
    char result = SMS_FAILED;
    if (poll(&p, 1, 500) > 0 && recv(c, &req, sizeof req, MSG_TRUNC) == sizeof req &&
        req.expires >= monotonic_ms() && req.expires <= monotonic_ms() + 15000)
        result = submit(modem, &req);
    send(c, &result, 1, MSG_NOSIGNAL);
    close(c);
}
