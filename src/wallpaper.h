#pragma once
#include "wall-format.h"
#ifndef WALL_PATH
#define WALL_PATH "/run/phone/.wallpaper.v1"
#endif
static int wall_fd=-1,wall_count,wall_index;
static pid_t wall_pid;
static int64_t wall_due;
static unsigned wall_pixels[H][W];
static int wall_length(int fd) {
    struct stat st;
    if(fd<0 || fstat(fd,&st) || !S_ISREG(st.st_mode) || st.st_size<=0 ||
       st.st_size>(off_t)(sizeof(struct wall_frame)*WALL_MAX) ||
       st.st_size%sizeof(struct wall_frame))return 0;
    return st.st_size/sizeof(struct wall_frame);
}
static unsigned wall_color(unsigned p){
    return ((p&0xf800)<<8)|((p&0x7e0)<<5)|((p&31)<<3);
}
static int wall_step(void) {
    static struct wall_frame frame;
    if(!wall_count || pread(wall_fd,&frame,sizeof frame,wall_index*sizeof frame)!=sizeof frame){
        wall_count=0;
        return 0;
    }
    for(int y=0;y<H;y++)for(int x=0;x<W;x++){
        unsigned p=frame.pixels[y][x];
        unsigned c=wall_color(p);
        // A light shade keeps the white standby text readable on bright photos.
        wall_pixels[y][x]=mix(c,0,45);
    }
    wall_due=tick+(frame.delay<20?100:frame.delay>600000?600000:frame.delay);
    wall_index=(wall_index+1)%wall_count;
    return 1;
}
static void wallpaper(void) {
    if(wall_fd>=0)close(wall_fd);
    wall_fd=-1;
    wall_index=wall_count=0;
    if(background==4){
        wall_fd=open(WALL_PATH,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
        wall_count=wall_length(wall_fd);
        if(!wall_step())background=-1;
    }
    theme_paper();
}
