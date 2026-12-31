// Run this test in a scratch directory on the host or CT07.
#define PACKAGE_ROOT "."
#define WALL_PATH "./.wallpaper.v1"
#define main ct07_entrypoint
#include "phone.c"
#undef main
#include <assert.h>

static void mock_file(const char *p) {
    int out=open(p,O_CREAT|O_EXCL|O_WRONLY,0755);
    assert(out>=0 && write(out,"PK\003\004demo",8)==8 && !close(out));
}
static void make_dir(const char *s) { assert(!mkdir(s,0755)); }
static void keytest(const char *s) {
    for(;*s;s++){ tick+=150;press(*s);render(); }
}
int main(void) {
    make_dir("os");make_dir("os/current");make_dir("os/current/usr");make_dir("os/current/usr/bin");
    make_dir("ct07-art");make_dir("ct07-art/notpipe");
    mock_file(pkg_source(0));mock_file(pkg_source(PIPE_ID));
    pkg_init();
    for(int i=0;i<PKG_COUNT;i++)assert(pkg_installed(i));
    physical_key=real=1;
    menu_sound=0;
    go(APP_LIBRARY);
    keytest("Dl2");
    assert(page==APP_REMOVE && pkg_selected==1 && sel==1);
    keytest("o");
    assert(page==APP_LIBRARY && pkg_installed(1));
    keytest("l2Uo");
    assert(page==INFO && !pkg_installed(1));
    pkg_init();
    assert(!pkg_installed(1) && pkg_installed(0));
    keytest("rl3");
    assert(page==APP_CATALOG && count==2 && !strcmp(labels[0],"MAX"));
    keytest("or");
    assert(page==APP_LIBRARY && sel==1 && pkg_installed(1));
    mock_file("upgrade");
    assert(!rename("upgrade",pkg_source(0)) && !pkg_installed(0));
    pkg_init();
    assert(pkg_installed(0) && pkg_installed(1));
    puts("Native apps: cancel, remove, persistence, reinstall and worker upgrade OK");

    make_dir("apps");
    int fd=open(pkg_source(0),O_RDONLY);
    assert(fd>=0 && copy_app(fd,"Test.jar","apps")==1);
    assert(copy_app(fd,"Test.jar","apps")==-1);
    assert(copy_app(fd,"Test.ctapp","apps")==1);
    assert(copy_app(fd,"../Test.jar","apps")==0);
    assert(copy_app(fd,"Test.apk","apps")==0);
    close(fd);
    assert(!unlink("apps/Test.jar") && !unlink("apps/Test.ctapp"));
    puts("Java and CT App file installation and collision handling OK");

    home();
    real=0;
    FILE *f=fopen(WALL_PATH,"wb");
    static struct wall_frame frame;
    frame.delay=120;
    frame.pixels[0][0]=0xf800;
    assert(f && fwrite(&frame,sizeof frame,1,f)==1);
    frame.delay=230;
    frame.pixels[0][0]=31;
    assert(fwrite(&frame,sizeof frame,1,f)==1 && !fclose(f));
    background=4;
    wallpaper();
    assert(wall_active() && wall_timeout()==120 && wall_pixels[0][0]>0x800000);
    tick+=120;
    assert(!wall_timeout() && wall_step() && wall_pixels[0][0]<256 && wall_due==tick+230);
    sleeping=2;
    assert(!wall_active());
    sleeping=0;
    go(MENU);assert(!wall_active());back();
    assert(wall_step() && wall_pixels[0][0]>0x800000);
    wall_pid=123;
    go(WALL_WAIT);
    mock_file(WALL_PATH ".new");
    wall_done(256);
    assert(page==INFO && access(WALL_PATH ".new",F_OK));
    back();wallpaper();
    assert(wall_count==2);
    background=-1;wallpaper();
    assert(!wall_count && wall_fd<0);
    puts("Wallpaper pause, repeat, rollback and reset OK");
    real=physical_key=1;
    assert(left_event(KEY_LEFTALT,1));tick+=799;
    assert(!left_timeout() && !shot_pending);
    tick++;
    assert(left_timeout() && shot_pending && page==HOME);
    shot_pending=0;
    assert(left_event(KEY_LEFTALT,0) && !left_due && !shot_pending);
    go(GALLERY);
    assert(left_event(KEY_LEFTALT,1));tick+=50;
    assert(!left_event(KEY_LEFTALT,0) && panel_owner==GALLERY && !shot_pending);
    panel_owner=-1;back();
    assert(left_event(KEY_LEFTALT,1));go(LOCK);tick+=850;
    assert(!left_timeout() && !shot_pending);back();
    go(LOCK);shot_request();assert(!shot_pending);back();
    int game[2];assert(!socketpair(AF_UNIX,SOCK_STREAM,0,game));
    go(JAVA);fd_app=game[0];
    assert(left_event(KEY_LEFTALT,1));tick+=50;
    assert(!left_event(KEY_LEFTALT,0));java_key('l',1);
    unsigned char buf[2];
    assert(recv(game[1],buf,2,MSG_DONTWAIT)==2 && buf[0]=='l' && buf[1]==('l'|128));
    assert(left_event(KEY_LEFTALT,1));tick+=810;
    assert(left_timeout() && shot_pending && recv(game[1],buf,2,MSG_DONTWAIT)<0);
    assert(left_event(KEY_LEFTALT,0));
    shot_pending=0;
    assert(left_event(KEY_LEFTALT,1));tick+=801;
    assert(left_event(KEY_LEFTALT,0) && shot_pending && !left_consumed);
    close(game[0]);close(game[1]);fd_app=-1;shot_pending=0;back();
    go(EDITOR);editing=5;assert(!shot_safe());back();
    go(GALLERY);
    assert(app_has_menu() && action_key[action_count-1]=='%');
    panel_owner=page;panel_sel=action_count-1;
    char k='o';
    assert(panel_key(&k) && shot_pending && panel_owner<0);
    shot_pending=0;
    real=0;home();
    make_dir("shots");
    int dir=open("shots",O_RDONLY|O_DIRECTORY);
    fb[0][0]=0x778899;
    assert(dir>=0 && shot_save(dir,123456789) && shot_save(dir,123456789));
    close(dir);
    puts("Left soft key shortcut, protected pages, menu and duplicate screenshot names OK");
}
