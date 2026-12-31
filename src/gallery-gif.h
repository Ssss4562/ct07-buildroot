#pragma once
// The decoder owns the compressed image. No uncompressed gallery files on C.
static int gif_socket=-1;
static int64_t gif_due;
static size_t gif_used;
static struct wall_frame gif_next;

static void gif_close(void) {
    if(gif_socket>=0)close(gif_socket);
    gif_socket=-1;
    gif_used=0;
}
static void gif_display(unsigned char *dst){
    for(int y=0;y<H;y++)for(int x=0;x<W;x++){
        unsigned c=gif_next.pixels[y][x];
        *dst++=(c>>8)&248;
        *dst++=(c>>3)&252;
        *dst++=(c&31)<<3;
    }
    gif_used=0;
    gif_due=tick+gif_next.delay;
}
static int gif_open(int fd,unsigned char *dst){
    int pair[2];
    gif_close();
    if(socketpair(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0,pair))return 0;
    pid_t pid=fork();
    if(!pid){
        if(dup2(fd,0)<0 || dup2(pair[1],1)<0)_exit(1);
        for(int n=3;n<4096;n++)close(n);
        execl("/usr/bin/picture","picture","--gallery",(char *)0);
        _exit(1);
    }
    close(pair[1]);
    gif_socket=pair[0];
    if(pid<0 || recv(gif_socket,&gif_next,sizeof gif_next,MSG_WAITALL)!=sizeof gif_next){
        gif_close();
        return 0;
    }
    gif_display(dst);
    return 1;
}
static void gif_read(void){
    ssize_t n=recv(gif_socket,(char *)&gif_next+gif_used,sizeof gif_next-gif_used,MSG_DONTWAIT);
    if(n>0)gif_used+=n;
    else if(!n || (errno!=EAGAIN && errno!=EINTR))gif_close();
}
