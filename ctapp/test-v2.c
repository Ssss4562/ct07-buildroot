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
#ifdef CTAPP_BUNDLE
    int sample=!strcmp(name,"Doom.ctapp")?0:!strcmp(name,"Buildroot.ctapp")?1:
               !strcmp(name,"Monitor.ctapp")?2:-1;
    if (sample>=0) {
        home();
        go(APP_LIBRARY);
        items();
        for (sel=0;sel<count-3 && pkg_rows[sel]!=SAMPLE_ID+sample;sel++) {}
        assert(sel<count-3);
        render();
        press('o');
    } else
#endif
    {
        int fd=open(name,O_RDONLY|O_CLOEXEC);
        assert(fd>=0);
        cta_open(fd);
        close(fd);
    }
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
// Exercise the real game socket and PCM worker with a local Bluetooth sink.
static int capture_socket(void) {
    int fd=socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC,0);
    struct sockaddr_un dst={.sun_family=AF_UNIX,.sun_path="/run/bt-pcm"};
    assert(fd>=0 && !bind(fd,(void *)&dst,sizeof dst));
    return fd;
}
static void check_audio(void) {
    int receiver=capture_socket(), pair[2];
    assert(!socketpair(AF_UNIX,SOCK_SEQPACKET,0,pair));
    go(CT_APP);
    cta_fd=pair[0];
    cta_game=1;
    struct doom_pcm pcm={.samples={1024,-1024}};
    assert(!cta_pcm_allowed());
    cta_caps=CTA_SOUND;
    int old=profile;
    profile=1;
    assert(!cta_pcm_allowed());
    profile=0;
    phone_state=1;
    assert(!cta_pcm_allowed());
    phone_state=0;
    assert(cta_pcm_allowed());
    assert(send(pair[1],&pcm,sizeof pcm,0)==sizeof pcm);
    assert(!cta_receive() && !cta_ready && cta_pcm_fd>=0);
    struct pollfd s={receiver,POLLIN,0};
    assert(poll(&s,1,3000)>0);
    int16_t samples[DOOM_FRAMES*2];
    assert(recv(receiver,samples,sizeof samples,MSG_TRUNC)==sizeof samples);
    assert(samples[0]>0 && samples[0]==-samples[1]);
    profile=old;
    press('r');
    assert(cta_pcm_fd<0 && !cta_pcm_pid);
    close(pair[1]);
    close(receiver);
    unlink("/run/bt-pcm");
    puts("Game stereo PCM, permission, silent profile, call priority and exit OK");
}
int main(void) {
    alarm(45);
    physical_key=real=1;
    tick=now();
    wallpaper();
#ifdef CTAPP_BUNDLE
    assert(access("/usr/bin/ct07-app",F_OK) && access("/usr/bin/ct07-doom",F_OK));
    pkg_init();
    assert(pkg_installed(SAMPLE_ID) && pkg_remove(SAMPLE_ID));
    pkg_init();
    assert(!pkg_installed(SAMPLE_ID) && pkg_install(SAMPLE_ID) && pkg_installed(SAMPLE_ID));
    puts("Bundled CT Apps catalog, removal and reinstall OK");
#endif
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
    open_app("Doom.ctapp",CTA_DOOM|CTA_SOUND);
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
    check_audio();
    if (!access("iwad.test",R_OK)) {
        int capture=!access("sfx.test",R_OK)?capture_socket():-1;
        open_app("Doom.ctapp",CTA_DOOM|CTA_SOUND);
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
        if (capture>=0) {
            struct pollfd p={capture,POLLIN,0};
            for (int i=0;i<60 && poll(&p,1,0)==0;i++) {
                receive_frame();
                assert(cta_game);
            }
            int16_t pcm[DOOM_FRAMES*2];
            assert(recv(capture,pcm,sizeof pcm,MSG_DONTWAIT|MSG_TRUNC)==sizeof pcm);
            int peak=0;
            for (int i=0;i<DOOM_FRAMES*2;i++) if (abs(pcm[i])>peak) peak=abs(pcm[i]);
            assert(peak>0);
            printf("IWAD menu effect reached PCM sink, peak %d\n",peak);
        }
        press('r');
        if (capture>=0) { close(capture); unlink("/run/bt-pcm"); }
        puts("DoomGeneric display, rotation, menu and exit OK");
    }
    puts("CTAPP2 PASS");
    return 0;
}
