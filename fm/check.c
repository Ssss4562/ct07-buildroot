#include <stdio.h>
#include <assert.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#include "protocol.h"
static int fd;
static struct fm_status read_status(void) {
    struct fm_status s;
    do {
        assert(recv(fd, &s, sizeof s, 0) == sizeof s);
    } while (s.seeking);
    printf("freq %d, level %d, rssi %d, scanned %d, stations %d\n", s.freq, s.level, s.rssi,
           s.scanned, s.count);
    return s;
}
static struct fm_status command(int cmd) {
    assert(send(fd, &cmd, sizeof cmd, MSG_NOSIGNAL) == sizeof cmd);
    return read_status();
}
int main(void) {
    setbuf(stdout, NULL);
    int pair[2];
    assert(!socketpair(AF_UNIX, SOCK_SEQPACKET, 0, pair));
    pid_t pid = fork();
    assert(pid >= 0);
    if (!pid) {
        close(pair[0]);
        assert(dup2(pair[1], 3) == 3);
        if (pair[1] != 3)
            close(pair[1]);
        execl("/usr/share/ct07/fm/start", "start", "959", "2", "--silent", (char *)NULL);
        _exit(1);
    }
    close(pair[1]);
    fd = pair[0];
    struct fm_status initial = read_status();
    assert(initial.freq == 959);
    if (!initial.speaker) {
        assert(command(FM_OUTPUT).speaker);
        assert(!command(FM_OUTPUT).speaker);
    }
    assert(command(FM_RECORD).recording);
    sleep(2);
    struct fm_status rec = command(FM_END_RECORD);
    while (rec.recording)
        rec = read_status();
    assert(rec.saved == 1 && rec.seconds >= 1);
    printf("WAV %s\n", rec.filename);
    assert(command(3).level == 3);
    assert(command(900).freq == 900);
    struct fm_status s = command(FM_SCAN);
    assert(s.scanned == FM_COUNT && s.count <= FM_COUNT);
    for (int i = 0; i < s.count; i++)
        assert(fm_valid(s.stations[i]) && (!i || s.stations[i] > s.stations[i - 1]));
    assert(fm_valid(command(FM_NEXT).freq));
    assert(fm_valid(command(FM_PREV).freq));

    close(fd);
    int status;
    assert(waitpid(pid, &status, 0) == pid && !status);
    puts("Muted FM test OK");
}
