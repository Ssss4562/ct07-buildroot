#define _GNU_SOURCE
#include "ussd.h"
#define CELL_EVENTS
#include <termios.h>
#include <sys/stat.h>
#include "port.h"
#include <signal.h>
#include "submit.h"
#include "confirm.h"
#include "calls.h"
#include "packet.h"
#include "stk.h"
#include "identity.h"
static void send_identity(int client, int first, int second) {
    struct identity id = {0};
    int channel[] = {first, second};
    char reply[1024];
    for (int i = 0; i < 2; i++) {
        if (state || voice_pending() || ack_count)
            break;
        if (!at(channel[i], "AT+CGSN\r", reply, sizeof reply, 1800))
            parse_cgsn(reply, id.imei[i]);
        explicit_bzero(reply, sizeof reply);
    }
    send(client, &id, sizeof id, MSG_NOSIGNAL);
    explicit_bzero(&id, sizeof id);
}
static void control(int server, int fd, int second) {
    int c = accept4(server, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC);
    if (c < 0)
        return;
    struct operation op;
    struct pollfd p = {c, POLLIN, 0};
    if (poll(&p, 1, 300) > 0 && recv(c, &op, sizeof op, MSG_TRUNC) == sizeof op &&
        op.expiry >= monotonic_ms() && op.expiry <= monotonic_ms() + 5000) {
        if (op.action == 'I') {
            send_identity(c, fd, second);
        } else if (op.action == 't' && !state && memchr(op.number, 0, sizeof op.number)) {
            stk_action(fd, atoi(op.number));
        } else if (op.action == 'u' && !state && memchr(op.number, 0, sizeof op.number) &&
                   ussd_valid(op.number)) {
            char cmd[128], b[4096];
            snprintf(cmd, sizeof cmd, "AT+CUSD=1,\"%s\",15\r", op.number);
            ussd_store(9, "");
            int rc = at(fd, cmd, b, sizeof b, 12000);
            if (rc > 0)
                ussd_store(4, "");
        } else if (op.action == 'c' && !state) {
            char b[512];
            at(fd, "AT+CUSD=2\r", b, sizeof b, 2000);
            unlink("/run/ussd");
        } else if (op.action == 'i' && !state && packet != 1)
            data_start(fd);
        else if (op.action == 'x' && packet == 1)
            data_stop(fd, 0);
        else
            call_command(fd, second, &op);
    }
    close(c);
}
static int status(int fd, const char *file, int *online) {
    char b[4096], op[40] = "", *s;
    int sim = 0, reg = 0, csq = 99;
    at(fd, "AT+CPIN?\r", b, sizeof b, 2500);
    if (strstr(b, "+CPIN: READY"))
        sim = 1;
    else if (strstr(b, "+CPIN: SIM PIN"))
        sim = 2;
    else if (strstr(b, "+CPIN: SIM PUK"))
        sim = 3;
    else if (strstr(b, "+CME ERROR: 10\r"))
        sim = 4;
    if (!at(fd, "AT+CREG?\r", b, sizeof b, 2000) && (s = strstr(b, "+CREG:")))
        sscanf(s, "+CREG: %*d,%d", &reg);
    if (!at(fd, "AT+CSQ\r", b, sizeof b, 2000) && (s = strstr(b, "+CSQ:")))
        sscanf(s, "+CSQ: %d", &csq);
    if ((reg == 1 || reg == 5) && !at(fd, "AT+COPS?\r", b, sizeof b, 2000) &&
        (s = strstr(b, "+COPS:")))
        sscanf(s, "+COPS: %*d,%*d,\"%32[^\"\r\n]", op);
    if (online)
        *online = sim == 1 && (reg == 1 || reg == 5);
    FILE *f = fopen("/run/cell.new", "w");
    if (!f)
        return sim;
    fprintf(f, "%d %d %d\n%s\n", sim, reg, csq, op);
    fclose(f);
    rename("/run/cell.new", file);
    return sim;
}
static int radio_mask(int fd) {
    char reply[1024], *p;
    int mask;
    if (!at(fd, "AT+EFUN?\r", reply, sizeof reply, 2500) &&
        (p = strstr(reply, "+EFUN:")) && sscanf(p, "+EFUN: %d", &mask) == 1)
        return mask;
    return -1;
}
static int port(const char *path) {
    int f = open(path, O_NOCTTY | O_RDWR | O_NONBLOCK | O_CLOEXEC);
    struct termios t;
    if (f < 0 || tcgetattr(f, &t))
        return -1;
    if (!strcmp(path, "/dev/radio/ptty2cmd1"))
        secondary_cmd = f;
    if (!strcmp(path, "/dev/radio/ptty2noti"))
        secondary_noti = f;
    cfmakeraw(&t);
    if (tcsetattr(f, TCSANOW, &t))
        return -1;
    char b[4096];
    if (at(f, "AT\r", b, sizeof b, 2500))
        return -1;
    at(f, "ATE0\r", b, sizeof b, 2000);
    at(f, "AT+CMEE=1\r", b, sizeof b, 2000);
    return f;
}
// SMS setup can return ERROR while the SIM is still starting after power-on.
static int sms_setup(int urc, int ackfd) {
    char reply[2048];
    unsigned failed = 0;
    if (ackfd >= 0) {
        if (at(ackfd, "AT+CSMS=1\r", reply, sizeof reply, 2000))
            failed |= 16;
        if (at(ackfd, "AT+CMGF=0\r", reply, sizeof reply, 2000))
            failed |= 32;
    }
    const char *cmd[] = {"AT+CSMS=1\r", "AT+CMGF=0\r", "AT+CPMS=\"SM\",\"SM\",\"SM\"\r",
                         "AT+CNMI=2,2,0,0,0\r", NULL};
    for (int i = 0; cmd[i]; i++)
        if (at(urc, cmd[i], reply, sizeof reply, 1600))
            failed |= 1U << i;
    fprintf(stderr, "SMS setup ack_channel=%d failed=%u\n", ackfd >= 0 ? 2 : 1, failed);
    return !failed;
}
int main(void) {
    int fd = port("/dev/radio/pttycmd1"), urc = port("/dev/radio/pttynoti"),
        second = port("/dev/radio/ptty2cmd1");
    if (fd < 0 || urc < 0 || second < 0)
        return 2;
    int urc2 = port("/dev/radio/ptty2noti");
    int ackfd = port("/dev/radio/pttycmd2");
    char b[4096];
    int mask = radio_mask(fd);
    if (mask != 1 && mask != 3) {
        at(fd, "AT+EGFB=0,1\r", b, sizeof b, 2000);
        at(fd, "AT+EGTYPE=2\r", b, sizeof b, 2000);
        at(fd, "AT+CGPRCO=0,\"\",\"\",\"\",\"\",2,1,1,0,1\r", b, sizeof b, 3000);
        at(fd, "AT+CGDCONT=0,\"IP\",\"\",,0,0\r", b, sizeof b, 3000);
        int r = at(fd, "AT+EFUN=1\r", b, sizeof b, 15000);
        mask = radio_mask(fd);
        fprintf(stderr, "EFUN=%d mask=%d\n", r, mask);
    }
    umask(077);
    const char *init[] = {"ATQ0V1\r",
                          "ATS0=0\r",
                          "AT+CRC=1\r",
                          "AT+ECPI=4294967295\r",
                          "AT+CSSN=1,1\r",
                          "AT+CLIP=1\r",
                          "AT+EAIC=2\r",
                          "AT+CLCC\r",
                          "AT+CUSD=1\r",
                          "AT+EIUSD=2,4,1,\"\",\"\",0\r",
                          "AT+EBOOT=0\r",
                          NULL};
    for (int i = 0; init[i]; i++) {
        int result = at(urc, init[i], b, sizeof b, 1600);
        if (result)
            fprintf(stderr, "init %d rc %d\n", i, result);
    }
    if (urc2 >= 0) {
        for (int i = 0; i <= 7; i++)
            if (at(urc2, init[i], b, sizeof b, 1600))
                fprintf(stderr, "SIM2 call init %d failed\n", i);
    }
    fprintf(stderr, "call indications ready\n");
    signal(SIGPIPE, SIG_IGN);
    int server = listener(SMS_PATH), ctrl = listener(CONTROL_PATH);
    if (server < 0 || ctrl < 0 || listen(ctrl, 16))
        return 3;
    int64_t update = 0;
    int dual_attempts = 0, sms_ready = 0, last_online = 0;
    int64_t next_sms = 0;
    for (int i = 0; !access("/run/baseband/ready", F_OK); i++) {
        allow_offer(fd);
        allow_offer(second);
        for (unsigned left = ack_count; left && ack_count; left--)
            confirm_delivery(ackfd >= 0 ? ackfd : fd);
        if (monotonic_ms() >= update) {
            int online = 0;
            status(fd, "/run/cell", &online);
            int sim2 = status(second, "/run/cell2", NULL);
            // Factory RIL powers slot 2 through the primary command channel.
            if (sim2 == 1 && mask != 3 && dual_attempts < 2 && !state && !voice_pending() &&
                !ack_count && packet != 1) {
                dual_attempts++;
                at(fd, "AT+EGFB=0,1\r", b, sizeof b, 2000);
                int rc = at(fd, "AT+EFUN=3\r", b, sizeof b, 10000);
                mask = radio_mask(fd);
                fprintf(stderr, "Dual SIM rc=%d mask=%d\n", rc, mask);
            }
            // CPIN may already be READY while the SMS subsystem still returns ERROR.
            // Start after registration and retry without restarting the daemon.
            if (online && !last_online)
                next_sms = monotonic_ms();
            last_online = online;
            if (online && !sms_ready && monotonic_ms() >= next_sms && !state && !voice_pending() &&
                !ack_count) {
                sms_ready = sms_setup(urc, ackfd);
                next_sms = monotonic_ms() + 15000;
            }
            update = monotonic_ms() + (i < 20 ? 3000 : 12000);
            if (packet == 1 && !at(fd, "AT+CGACT?\r", b, sizeof b, 2500) &&
                !strstr(b, "+CGACT: 1, 1") && !strstr(b, "+CGACT: 1,1")) {
                system("/etc/packet down");
                data_status(-9);
            }
        }
        int sms_slot = next_sms_slot();
        if (sms_slot > 0) {
            char cmd[64], hex[650];
            snprintf(cmd, sizeof cmd, "AT+CMGR=%d,1\r", sms_slot);
            if (!at(urc, cmd, b, sizeof b, 2200)) {
                char *p = strstr(b, "+CMGR:");
                if (p && (p = strchr(p, '\n')) && sscanf(p, " %640[0-9A-Fa-f]", hex) == 1)
                    store_received(hex);
            }
        }
        if (*proactive)
            stk_event(fd);
        if (state)
            calls(call_slot == 2 ? second : fd);
        else {
            calls(fd);
            if (!state && mask == 3)
                calls(second);
        }
        struct pollfd f[] = {{ctrl, POLLIN, 0},
                             {state ? -1 : server, POLLIN, 0},
                             {fd, POLLIN, 0},
                             {urc, POLLIN, 0},
                             {ackfd, POLLIN, 0},
                             {second, POLLIN, 0},
                             {urc2, POLLIN, 0}};
        int n = poll(f, 7, ack_count || voice_events[0].offer_id || voice_events[1].offer_id ? 0 : (state ? 450 : 1500));
        if (n <= 0)
            continue;
        if (f[0].revents & POLLIN)
            control(ctrl, fd, second);
        else if (f[1].revents & POLLIN)
            sms_handle(server, fd);
        for (int j = 2; j < 7; j++) {
            if (!(f[j].revents & POLLIN))
                continue;
            int r = read(f[j].fd, b, sizeof b);
            if (r > 0)
                events(f[j].fd, b, r);
        }
    }
    route(0);
    unlink("/run/call");
    unlink("/run/cell");
    unlink("/run/cell2");
    return 1;
}
