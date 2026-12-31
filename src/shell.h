#pragma once
#include <pty.h>

// One local PTY. Keep the command history and scrollback in memory only.
enum { SH_ROWS = 12, SH_LINES = 128, SH_HISTORY = 8 };
static int shell_fd = -1;
static pid_t shell_pid;
static struct {
    char lines[SH_LINES][160], history[SH_HISTORY][sizeof entry], draft[sizeof entry];
    int row, used, scroll, length, pixels, escape, cr, hist, selected;
    char utf[5];
    unsigned pending, bytes;
} term;

static void shell_clear(void) {
    explicit_bzero(term.lines, sizeof term.lines);
    term.row = term.scroll = term.length = term.pixels = term.escape = term.cr = 0;
    term.pending = term.bytes = 0;
    term.used = 1;
}
static void shell_newline(void) {
    term.row = (term.row + 1) % SH_LINES;
    if (term.used < SH_LINES) term.used++;
    if (term.scroll && term.scroll < term.used - SH_ROWS) term.scroll++;
    term.lines[term.row][0] = 0;
    term.pixels = term.length = 0;
}
static void shell_put(const char *s) {
    int w = width(0, s), n = strlen(s);
    if (term.pixels + w > 224 || term.length + n >= (int)sizeof term.lines[0])
        shell_newline();
    memcpy(term.lines[term.row] + term.length, s, n + 1);
    term.length += n;
    term.pixels += w;
}
// Process split UTF-8 characters, CRLF, progress updates and basic CSI controls.
static void shell_feed(unsigned char c) {
    if (term.pending) {
        if ((c & 0xc0) == 0x80) {
            term.utf[term.bytes++] = c;
            if (!--term.pending) {
                term.utf[term.bytes] = 0;
                shell_put(term.utf);
            }
            return;
        }
        term.pending = 0;
        shell_put("?");
    }
    if (term.escape == 1) {
        term.escape = c == '[' ? 2 : 0;
        return;
    }
    if (term.escape == 2) {
        if (c >= 64 && c <= 126) term.escape = 0;
        return;
    }
    if (c == 27) { term.escape = 1; return; }
    if (c == '\r') { term.cr = 1; return; }
    if (c == '\n') { term.cr = 0; shell_newline(); return; }
    if (term.cr) {
        term.cr = term.length = term.pixels = 0;
        term.lines[term.row][0] = 0;
    }
    if (c == '\b') {
        char *s = term.lines[term.row];
        erase(s);
        term.length = strlen(s);
        term.pixels = width(0, s);
    } else if (c == '\t') shell_put("    ");
    else if (c >= 32 && c < 127) shell_put((char[]){c,0});
    else if (c >= 194 && c <= 244) {
        term.pending = c < 224 ? 1 : c < 240 ? 2 : 3;
        term.utf[0] = c;
        term.bytes = 1;
    } else if (c >= 128) shell_put("?");
}
static void shell_close(void) {
    if (shell_fd >= 0) {
        close(shell_fd);
        shell_fd = -1;
    }
    if (shell_pid > 0) kill(shell_pid, SIGHUP);
    shell_pid = 0;
    explicit_bzero(&term, sizeof term);
    explicit_bzero(entry, sizeof entry);
    lastkey = -1;
}
static int shell_start(void) {
    struct winsize size = {.ws_row = SH_ROWS, .ws_col = 30};
    int master;
    pid_t pid = forkpty(&master, NULL, NULL, &size);
    if (pid < 0) return 0;
    if (!pid) {
        sigset_t empty;
        sigemptyset(&empty);
        sigprocmask(SIG_SETMASK, &empty, NULL);
        signal(SIGINT, SIG_DFL);
        signal(SIGQUIT, SIG_DFL);
        signal(SIGTSTP, SIG_DFL);
        signal(SIGTTIN, SIG_DFL);
        signal(SIGTTOU, SIG_DFL);
        signal(SIGHUP, SIG_DFL);
        signal(SIGCHLD, SIG_DFL);
        signal(SIGPIPE, SIG_DFL);
        signal(SIGUSR1, SIG_DFL);
        for (int i = 3; i < 256; i++) close(i);
        if (chdir("/")) _exit(126);
        unsetenv("ENV");
        setenv("TERM", "dumb", 1);
        setenv("PS1", "# ", 1);
        setenv("HISTFILE", "", 1);
        setenv("HOME", "/", 1);
        execl("/bin/sh", "sh", "-i", (char *)0);
        _exit(127);
    }
    shell_pid = pid;
    shell_fd = master;
    if (fcntl(master, F_SETFD, FD_CLOEXEC) || fcntl(master, F_SETFL, O_NONBLOCK)) {
        shell_close();
        return 0;
    }
    shell_clear();
    editing = 6;
    mode = 2;
    lastkey = -1;
    explicit_bzero(entry, sizeof entry);
    return 1;
}
static int shell_poll(void) {
    // Bound work per frame, even for a command with continuous output.
    unsigned char b[4096];
    ssize_t n = read(shell_fd, b, sizeof b);
    if (n < 0 && (errno == EAGAIN || errno == EINTR)) return 0;
    if (n > 0) {
        for (ssize_t i = 0; i < n; i++) shell_feed(b[i]);
    } else {
        close(shell_fd);
        shell_fd = -1;
        shell_newline();
        shell_put(tr("Shell закрыт"));
        term.scroll = 0;
    }
    return 1;
}
static void shell_screen(void) {
    if (page == SHELL_CONFIRM) {
        header(tr("Открыть Shell?"), 0);
        selection(4, 66, 232, 196, 0);
        center(120, 98, 2, INK, tr("Доступ root"));
        center(120, 132, 1, INK, tr("Команды могут"));
        center(120, 155, 1, INK, tr("стереть данные или"));
        center(120, 178, 1, INK, tr("повредить систему."));
        center(120, 222, 0, INK, tr("Нажмите ОК для запуска"));
        soft("", tr("Запуск"), tr("Назад"));
        return;
    }
    header("Shell", 0);
    box(0, 48, 240, 242, 0x081622, 255);
    int top = (term.row + SH_LINES + 1 - term.used) % SH_LINES;
    int end = term.used - term.scroll;
    for (int i = end > SH_ROWS ? end - SH_ROWS : 0, y = 63; i < end; i++, y += 17)
        text(6, y, 0, 0xd9f1fb, term.lines[(top + i) % SH_LINES]);
    if (term.used > SH_ROWS) {
        int h = 200 * SH_ROWS / term.used;
        box(235, 51, 3, 200, 0x2b4156, 255);
        box(235, 251-h-(200-h)*term.scroll/(term.used-SH_ROWS), 3, h, 0x72e6c1, 255);
    }
    box(0, 255, 240, 35, 0x183449, 255);
    const char *s = entry;
    int pixels = width(0, s);
    while (*s && pixels > 170) pixels -= glyph(0, &s)->advance;
    text(5, 278, 1, 0x72e6c1, ">");
    text(21, 278, 0, WHITE, s);
    if (shell_fd >= 0) box(22 + pixels, 264, 2, 17, 0x72e6c1, 255);
    right(235, 278, 0, 0x9dd3fe, modes[mode]);
    soft("", shell_fd >= 0 ? tr("Ввод") : "", *entry && shell_fd >= 0 ? tr("Стереть") : tr("Выйти"));
}
static void shell_submit(void) {
    char line[sizeof entry + 1];
    size_t n = strlen(entry);
    memcpy(line, entry, n);
    line[n++] = '\n';
    if (write(shell_fd, line, n) != (ssize_t)n) {
        shell_newline();
        shell_put(tr("Ошибка ввода"));
        return;
    }
    if (*entry && (!term.hist || strcmp(entry, term.history[0]))) {
        memmove(term.history[1], term.history[0], sizeof term.history - sizeof term.history[0]);
        copy_text(term.history[0], sizeof term.history[0], entry);
        if (term.hist < SH_HISTORY) term.hist++;
    }
    term.selected = term.scroll = 0;
    *entry = 0;
}
static void shell_key(char k) {
    if (page == SHELL_CONFIRM) {
        if (k == 'r') back();
        else if (k == 'e') home();
        else if (k == 'o' && physical_key && real) {
            if (shell_start()) page = SHELL;
            else { back(); info(tr("Ошибка запуска Shell")); }
        }
        return;
    }
    if (k == 'e' || k == 'Q' || (k == 'r' && (!*entry || shell_fd < 0))) {
        if (k == 'e') home();
        else { shell_close(); back(); }
        return;
    }
    if (k >= '0' && k <= '9' && shell_fd >= 0) {
        tapkey(k - '0');
        return;
    }
    lastkey = -1;
    if (k == 'U' && term.scroll + SH_ROWS < term.used) term.scroll++;
    if (k == 'D' && term.scroll) term.scroll--;
    if (k == 'C') shell_clear();
    if (shell_fd < 0) return;
    if (k == 'L' && term.selected < term.hist) {
        if (!term.selected) copy_text(term.draft, sizeof term.draft, entry);
        copy_text(entry, sizeof entry, term.history[term.selected]);
        term.selected++;
    } else if (k == 'R' && term.selected) {
        term.selected--;
        copy_text(entry, sizeof entry, term.selected ? term.history[term.selected-1] : term.draft);
    } else if (k == 'r') erase(entry);
    else if (k == '#') {mode = (mode + 1) % 7;lastkey=-1;}
    else if (k == '*') { symbol_sel = 0; symbol_page = 1; }
    else if (k == 'X') { *entry = 0; term.selected = 0; }
    else if (k == 'o' && physical_key && real) shell_submit();
    else if (k == 'I' && physical_key && real) {
        if (write(shell_fd, "\003", 1) != 1) {
            shell_newline();
            shell_put(tr("Ошибка Ctrl+C"));
        }
        term.scroll = 0;
    }
}
