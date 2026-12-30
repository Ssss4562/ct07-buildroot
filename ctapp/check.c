// Device test using the same CT Apps file browser and drawing routines as the UI.
#define main ct07_entrypoint
#include "../src/phone.c"
#undef main
#include <assert.h>
static void shot(const char *dst) {
    render();
    FILE *f = fopen(dst,"wb");
    assert(f);
    ppm(f);
    fclose(f);
}
static void app_frame(void) {
    struct pollfd p = {cta_fd, POLLIN, 0};
    assert(poll(&p,1,3000)>0);
    cta_receive();
}
static int contains(const char *s) {
    for (unsigned i=0; i<cta.count; i++) if (!strcmp(cta.item[i].str,s)) return 1;
    return 0;
}
static void sample(const char *name,const char *actions,const char *expect,const char *dst) {
    home();
    go(APPS);
    sel=10;
    press('o');
    assert(page==FILES && kind==11);
    for (sel=0;sel<nf && strcmp(files[sel],name);sel++) {}
    assert(sel<nf);
    press('o');
    assert(page==CT_APP && cta_pid>0);
    pid_t pid=cta_pid;
    app_frame();
    assert(cta_ready);
    for (const char *key=actions;*key;key++) {
        press(*key);
        app_frame();
        assert(cta_ready);
    }
    assert(contains(expect));
    shot(dst);
    press('r');
    assert(cta_fd<0 && page==FILES);
    assert(waitpid(pid,NULL,0)==pid);
    printf("%s OK\n",name);
}
static void reject(const char *src) {
    home();
    int fd=open("bad.ctapp",O_CREAT|O_TRUNC|O_RDWR,0600);
    assert(fd>=0 && write(fd,src,strlen(src))==(ssize_t)strlen(src));
    cta_open(fd);
    close(fd);
    pid_t pid=cta_pid;
    app_frame();
    assert(page==INFO && cta_fd<0);
    assert(waitpid(pid,NULL,0)==pid);
}
int main(void) {
    alarm(15);
    tick=now();
    real=physical_key=1;
    wallpaper();
    sample("Score.ctapp","oooRo","3","score.ppm");
    sample("Tip.ctapp","2000oo","1100.00 руб.","tip.ppm");
    reject("UNKNOWN\nfunction frame() end\n");
    reject("CTAPP/1 bad\nfunction frame() while true do end end\n");
    reject("CTAPP/1 bad\nfunction frame() os.execute('true') end\n");
    puts("Bad header, runaway code and unavailable OS API rejected");
    return 0;
}
