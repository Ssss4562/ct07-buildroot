#include "control.h"
#include <sys/wait.h>
static int call_slot = 1;
static int state, voice = -1, muted, failed, audiofail;
static char peer[20];
static int64_t since;
static pid_t audio;
static void route(int on) {
    if (!on) {
        if (voice >= 0)
            close(voice);
        voice = -1;
        muted = 0;
        if (audio > 0)
            waitpid(audio, NULL, 0);
        audio = 0;
        audiofail = 0;
        return;
    }
    if (audio > 0 && waitpid(audio, NULL, WNOHANG) == audio) {
        close(voice);
        voice = -1;
        audio = 0;
        audiofail = 1;
    }
    if (audio || audiofail)
        return;
    int p[2];
    if (pipe2(p, O_CLOEXEC)) {
        audiofail = 1;
        return;
    }
    audio = fork();
    if (!audio) {
        dup2(p[0], 0);
        close(p[0]);
        close(p[1]);
        execl("/usr/bin/talk", "talk", "--call", (char *)0);
        _exit(127);
    }
    close(p[0]);
    if (audio < 0) {
        close(p[1]);
        audio = 0;
        audiofail = 1;
        return;
    }
    voice = p[1];
}
static void publish_call(void) {
#ifdef CT07_TEST_CALLS
    return;
#endif
    FILE *f = fopen("/run/call.new", "w");
    if (!f)
        return;
    fprintf(f, "%d %lld %d %d %d %d\n%s\n", state, (long long)since, muted, failed, audiofail, call_slot, peer);
    fclose(f);
    rename("/run/call.new", "/run/call");
}
static int parse_call(char *b, char *who) {
    char *p = b;
    int s, dir, type;
    while ((p = strstr(p, "+CLCC:"))) {
        char addr[32] = "";
        type = 0;
        int n =
            sscanf(p, "+CLCC: %*d,%d,%d,%*d,%*d, \"%30[+0123456789]\",%d", &dir, &s, addr, &type);
        p += 6;
        if (n < 2 || s < 0 || s > 5)
            continue;
        if (n >= 3 && strlen(addr) <= 16)
            snprintf(who, 20, "%s%.16s", type == 145 && addr[0] != '+' ? "+" : "", addr);
        return s + 1;
    }
    return IDLE;
}
// Stock GsmCallTrackerHelper and requestSetCallIndication use mode 0
// to let the modem proceed to ringing. Only the green key sends ATA.
static void allow_offer(int fd) {
    struct voice_event *v = &voice_events[slot_index(fd)];
    if (!v->offer_id)
        return;
    char cmd[64], b[1024];
    snprintf(cmd, sizeof cmd, "AT+EAIC=0,%d,%d\r", v->offer_id, v->offer_seq);
    v->offer_id = 0;
    int rc = at(fd, cmd, b, sizeof b, 1600);
    fprintf(stderr, "MD1 offer ack=%d\n", rc);
}
static void calls(int fd) {
    int index = slot_index(fd);
    if (state && call_slot != index + 1)
        return;
    struct voice_event *v = &voice_events[index];
    char b[4096], who[20] = "";
    int rc = at(fd, "AT+CLCC\r", b, sizeof b, 1600);
    if (rc && monotonic_ms() >= v->ringing)
        return;
    int next = parse_call(b, who);
    if (next == ACTIVE || next == DIALING || next == ALERTING)
        v->ringing = 0;
    if (!next && monotonic_ms() < v->ringing) {
        next = INCOMING;
        strcpy(who, v->event_number);
    }
    if (!next)
        *v->event_number = 0;
    if (next != state) {
        if (next == ACTIVE || !state)
            since = monotonic_ms();
        if (next) {
            failed = 0;
            call_slot = index + 1;
        }
        state = next;
    }
    if (!state)
        *peer = 0;
    else if (*who)
        strcpy(peer, who);
    route(state >= ACTIVE && state <= ALERTING);
    publish_call();
}
static void call_command(int first, int second, const struct operation *op) {
    if (op->action == 'd' && (state || voice_pending() || (op->slot != 1 && op->slot != 2)))
        return;
    int slot = op->action == 'd' ? op->slot : call_slot;
    int fd = slot == 2 ? second : first;
    if (fd < 0)
        return;
    struct voice_event *v = &voice_events[slot - 1];
    char b[4096], cmd[48];
    if (op->action == 'd' && !state && memchr(op->number, 0, sizeof op->number) &&
        voice_number(op->number)) {
        snprintf(cmd, sizeof cmd, "ATD%s;\r", op->number);
        strcpy(peer, op->number);
        call_slot = slot;
        state = DIALING;
        failed = 0;
        since = monotonic_ms();
        publish_call();
        int rc = at(fd, cmd, b, sizeof b, 4000);
        if (rc > 0) {
            failed = 1;
            state = IDLE;
            *peer = 0;
        }
    } else if (op->action == 'v') {
        // A queued digit must never spill into another call or onto the other SIM.
        char digit = op->number[0];
        if (state != ACTIVE || op->slot != call_slot || op->expiry - 4500 < since ||
            !digit || op->number[1] || !strchr("0123456789*#", digit))
            return;
        snprintf(cmd, sizeof cmd, "AT+VTS=%c\r", digit);
        at(fd, cmd, b, sizeof b, 1200);
        explicit_bzero(b, sizeof b);
    } else if (op->action == 'a' && state == INCOMING) {
        v->ringing = 0;
        if (at(fd, "ATA\r", b, sizeof b, 3500) > 0)
            failed = 1;
    } else if (op->action == 'h' && state) {
        v->ringing = 0;
        if (at(fd, "AT+CHUP\r", b, sizeof b, 2500) != 0)
            at(fd, "ATH\r", b, sizeof b, 1500);
    } else if (voice >= 0 && strchr("+-m", op->action)) {
        if (write(voice, &op->action, 1) == 1 && op->action == 'm')
            muted = !muted;
    }
    publish_call();
}
