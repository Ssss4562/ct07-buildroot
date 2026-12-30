#include <sys/socket.h>
// The trusted media helper is launched only for the separate notPipe slot.
static void pipe_service(int quiet) {
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair))
        fail("pipe socket");
    pid_t parent = getpid(), child = fork();
    if (child < 0)
        fail("helper");
    if (!child) {
        if (prctl(PR_SET_PDEATHSIG, SIGKILL) || getppid() != parent || dup2(pair[1], 0) < 0 ||
            dup2(pair[1], 1) < 0)
            _exit(70);
        for (int i = 3; i < 4096; i++)
            close(i);
        execl(BASE "/notpipe/media", "media", quiet ? "silent" : "normal", (char *)0);
        _exit(70);
    }
    close(pair[1]);
    if (dup2(pair[0], 4) < 0)
        fail("pipe descriptor");
    if (pair[0] != 4)
        close(pair[0]);
}
