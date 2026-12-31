#define main ct07_entrypoint
#include "phone.c"
#undef main
#include <assert.h>

static void shell_wait(const char *line) {
    int64_t before = now();
    while (now() - before < 3500 && shell_fd >= 0) {
        struct pollfd p = {shell_fd, POLLIN, 0};
        if (poll(&p, 1, 100) > 0) shell_poll();
        for (int i = 0; i < term.used; ++i)
            if (!strcmp(term.lines[i], line)) return;
    }
    for (int i = 0; i < term.used; ++i)
        fprintf(stderr, "%s\n", term.lines[i]);
    fprintf(stderr, "Expected: %s\n", line);
    abort();
}
static void shell_type(const char *s) {
    while (*s) {
        tick += 150;
        press(*s++);
        render();
    }
}
int main(void) {
    signal(SIGPIPE, SIG_IGN);
    booting = 0;
    wallpaper();
    go(SETTINGS);
    shell_type("Uoo");
    assert(page == SHELL_CONFIRM && shell_fd < 0);
    real = 1;
    shell_type("o");
    assert(page == SHELL_CONFIRM && shell_fd < 0);
    physical_key = 1;
    shell_type("o");
    assert(page == SHELL && shell_fd >= 0 && shell_pid > 0);
    pid_t child = shell_pid;
    shell_wait("# ");
    shell_type("2223**o");
    assert(!strcmp(entry, "cd|"));
    shell_type("r0");
    strcat(entry, "/dev");
    shell_type("o");
    shell_wait("# ");
    strcpy(entry, "pwd");
    shell_type("o");
    shell_wait("/dev");
    shell_wait("# ");
    shell_type("LL");
    assert(!strcmp(entry, "cd /dev"));
    shell_type("RR");
    assert(!*entry);
    strcpy(entry,"sh -c 'echo READY; exec sleep 12'");
    shell_type("o");
    shell_wait("READY");
    shell_type("l1");
    shell_wait("# ");
    strcpy(entry, "echo test | wc -c");
    shell_type("o");
    shell_wait("5");
    shell_wait("# ");
    strcpy(entry, "echo Привет");
    shell_type("o");
    shell_wait("Привет");
    render();
#ifdef SHELL_PREVIEW
    ppm(stdout);
#endif
    for (int i = 0; i < 300; i++) shell_feed('\n');
    shell_type("UU");
    assert(term.used == SH_LINES && term.scroll == 2);
    shell_type("l6");
    assert(term.used == 1 && !term.scroll);
    shell_type("e");
    assert(page == HOME && shell_fd == -1 && !term.hist && !*entry);
    assert(waitpid(child, NULL, 0) == child);
    fprintf(stderr,"Shell PTY, control keys, history, UTF-8, scrollback and exit OK\n");
}
