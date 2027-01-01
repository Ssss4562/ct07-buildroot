// Run inside a disposable Buildroot VM. Exercise the real UI socket and chroot.
#define main ct07_entrypoint
#include "../src/phone.c"
#undef main
#include <assert.h>

static void receive_frame(void) {
    struct pollfd s={cta_fd,POLLIN,0};
    assert(poll(&s,1,12000)>0);
    cta_receive();
    render();
}
static int contains_text(const char *s) {
    for (unsigned i=0;i<cta.count;i++) if (strstr(cta.item[i].str,s)) return 1;
    return 0;
}
static void open_app(const char *name,int expected) {
    int fd=open(name,O_RDONLY|O_CLOEXEC);
    assert(fd>=0);
    cta_open(fd);
    close(fd);
    assert(page==CT_APP && cta_caps==expected);
    if (expected) {
        assert(cta_pending>=0 && cta_fd<0);
        render();
        physical_key=0;
        press('o');
        assert(cta_fd<0);
        physical_key=1;
        press('o');
        assert(cta_pending<0 && cta_fd>=0);
    }
    receive_frame();
    assert(cta_ready);
}
static void keys(const char *s) {
    while (*s) {
        press(*s++);
        receive_frame();
    }
}
int main(void) {
    alarm(45);
    physical_key=real=1;
    tick=now();
    wallpaper();
    assert(cta_permissions("CTAPP/2 Bad\n-- caps bogus\n")<0);
    int f=open("Buildroot.ctapp",O_RDONLY);
    assert(f>=0);
    cta_open(f);
    close(f);
    assert(cta_pending>=0);
    press('r');
    assert(cta_pending<0 && !cta_caps && cta_fd<0);
    open_app("limits.ctapp",CTA_FS|CTA_CMD);
    assert(contains_text("limits"));
    press('r');
    open_app("clock.ctapp",CTA_TIMER);
    assert(contains_text("clock"));
    press('r');
    puts("Reject unknown grants, cancel, read and command limits, timer-only app OK");
    open_app("Score.ctapp",0);
    keys("oooRo");
    assert(contains_text("3"));
    press('r');
    open_app("Doom.ctapp",CTA_DOOM);
    assert(contains_text("doom.wad"));
    keys("l");
    assert(contains_text("Огонь"));
    keys("oD");
    assert(contains_text("doom2.wad"));
    keys("o");
    assert(page==INFO && strstr(notice,"doom2.wad") && cta_fd<0);
    back();
    puts("CT Apps 1, permission gate, IWAD selector and missing file OK");
    open_app("Monitor.ctapp",CTA_FS);
    assert(cta.count==2 && isdigit((unsigned char)cta.item[1].str[0]));
    receive_frame();
    keys("l");
    assert(!strcmp(cta.left,"Дальше"));
    keys("ol");
    assert(!strcmp(cta.left,"Пауза"));
    press('r');
    puts("AGENTS.md Monitor example, tick and pause OK");
    open_app("Buildroot.ctapp",15);
    keys("o");
    assert(contains_text("Linux"));
    keys("lDo");
    assert(contains_text("MemTotal"));
    keys("lDo");
    assert(!contains_text("Нет данных") && cta_ready);
    keys("lDo");
    assert(contains_text("Filesystem"));
    keys("lDDDo");
    assert(page==SHELL_CONFIRM && cta_fd<0);
    back();
    puts("Rootfs, BusyBox diagnostics and terminal confirmation OK");
    open_app("probe.ctapp",CTA_NET|CTA_SOUND);
    assert(contains_text("ready"));
    receive_frame();
    assert(contains_text("tick"));
    keys("o");
    assert(contains_text("safe"));
    press('r');
    puts("Timer, sound packet, denied reads, blocked plain HTTP OK");
    if (!access("iwad.test",R_OK)) {
        open_app("Doom.ctapp",CTA_DOOM);
        keys("o");
        assert(cta_game==1 && cta_fd>=0);
        receive_frame();
        assert(cta_game && cta_ready);
        press('0');
        assert(cta_wide);
        render();
        press('l');
        cta_game_key('l',1);
        receive_frame();
        assert(cta_game && cta_ready);
        press('r');
        puts("DoomGeneric display, rotation, menu and exit OK");
    }
    puts("CTAPP2 PASS");
    return 0;
}
