#define _GNU_SOURCE
#include <assert.h>
#include <sys/wait.h>
#include "port.h"
#include "submit.h"

static void exchange(int fd, const char *expected, const char *answer) {
    char b[512] = {0};
    int n = recv(fd, b, sizeof b - 1, 0);
    assert(n > 0 && !strcmp(b, expected));
    assert(send(fd, answer, strlen(answer), 0) == (int)strlen(answer));
}
static void mock(char expected) {
    int sockets[2];
    assert(!socketpair(AF_UNIX, SOCK_SEQPACKET, 0, sockets));
    pid_t child = fork();
    assert(child >= 0);
    if (!child) {
        close(sockets[0]);
        int fd = sockets[1];
        exchange(fd, "AT+CREG?\r",
                 expected == SMS_OFFLINE ? "\r\n+CREG: 0,2\r\nOK\r\n" : "\r\n+CREG: 0,1\r\nOK\r\n");
        if (expected == SMS_OFFLINE)
            _exit(0);
        exchange(fd, "AT+CMGF=0\r", "\r\nOK\r\n");
        exchange(fd, "AT+CMGS=17\r", "\r\n> ");
        exchange(fd, "0001000B912143658709F1000804042F0021\032",
                 expected == SMS_ACCEPTED ? "\r\n+CMGS: 3\r\nOK\r\n"
                 : expected == SMS_FAILED ? "\r\n+CMS ERROR: 302\r\n"
                                          : "\r\nOK\r\n");
        _exit(0);
    }
    close(sockets[1]);
    struct sms_request req = {
        .expires = monotonic_ms() + 15000, .number = "+12345678901", .text = "Я!"};
    assert(submit(sockets[0], &req) == expected);
    close(sockets[0]);
    int status = 0;
    assert(waitpid(child, &status, 0) == child && !status);
}
int main(void) {
    char b[330], s[72];
    memset(s, 'A', 71);
    s[71] = 0;
    assert(sms_pdu("+123456789012345", s, b) < 0);
    s[70] = 0;
    assert(sms_pdu("+123456789012345", s, b) == 155);
    assert(sms_pdu("12345678", "ё", b) == 13 && !strcmp(b, "0001000881214365870008020451"));
    assert(sms_pdu("12345678", "", b) < 0);
    assert(sms_pdu("12345678", "\xf0\x80", b) < 0);
    assert(sms_pdu("12345678", "\xe0\x80", b) < 0);
    assert(sms_pdu("12345678\rAT", "abc", b) < 0);
    assert(!sms_number("+1234567890123456") && !sms_number("123"));
    mock(SMS_ACCEPTED);
    mock(SMS_OFFLINE);
    mock(SMS_FAILED);
    mock(SMS_UNKNOWN);
    puts("SMS encoding, AT mock, no network, error and ambiguous replies OK");
}
