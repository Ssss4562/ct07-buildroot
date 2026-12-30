// No ALSA output. Run from the directory containing the silent fixtures.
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
static void sample(const char *file, int pixels, int external) {
    int filefd = open(file,O_RDONLY|O_CLOEXEC);
    int pair[2];
    assert(filefd>=0 && !socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,pair));
    int art=cover_file(file);
    assert((art>=0)==external);
    pid_t pid=fork();
    if (!pid) {
        assert(dup2(pair[1],0)==0 && dup2(filefd,3)==3 && !fcntl(3,F_SETFD,0));
        if (art>=0) assert(dup2(art,4)==4);
        execl(CT07_PLAYER,"ct07-play","--check",art>=0?"--art":NULL,(char *)NULL);
        _exit(2);
    }
    assert(pid>0);
    close(pair[1]);
    if (art>=0) close(art);
    close(filefd);
    play_fd=pair[0];
    frame_w=frame_h=player_ready=0;
    struct pollfd p={play_fd,POLLIN,0};
    assert(poll(&p,1,5000)>0);
    receive_player();
    assert(player_ready && !progress.video && frame_w==pixels && frame_h==pixels);
    if (pixels) {
        uint16_t mid=player_pixels[48*96+48];
        if (external) assert((mid&31)>20);
        else assert((mid>>11)>20);
        page=AUDIO;
        winamp=0;
        shot("cover.ppm");
        winamp=1;
        shot("amp.ppm");
        page=HOME;
        shot("widget.ppm");
    }
    send(play_fd,"!",1,MSG_NOSIGNAL);
    close(play_fd);
    play_fd=-1;
    assert(waitpid(pid,NULL,0)==pid);
    printf("%s %d x %d OK\n",file,frame_w,frame_h);
}
int main(void) {
    alarm(22);
    tick=now();
    wallpaper();
    queue.dir=open(".",O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    queue.count=2;
    strcpy(queue.name[0],"Sound test.mp3");
    strcpy(queue.name[1],"Track 02.mp3");
    strcpy(track,"Sound test");
    sample("silent.mp3",0,0);
    sample("embedded.mp3",96,0);
    sample("side.mp3",96,1);
    sample("bad.mp3",0,1);
    return 0;
}
