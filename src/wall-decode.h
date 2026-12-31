#pragma once
#include "wall-format.h"

// The viewer fits the entire image. Wallpapers fill the screen without stretching.
static int wall_write(const unsigned char *p,int w,int h,int channels,int delay,int fit) {
    if(w<1 || h<1 || w>8192 || h>8192)return 0;
    static struct wall_frame frame;
    frame.delay=delay<20?100:delay;
    int a=240,b=320;
    if((w*320>h*240)==fit) b=(h*240+w/2)/w;
    else a=(w*320+h/2)/h;
    if(!a)a=1;
    if(!b)b=1;
    int x0=(240-a)/2,y0=(320-b)/2;
    for(int y=0;y<320;y++){
        if(y<y0 || y>=y0+b)continue;
        int sy=(int64_t)(y-y0)*h/b;
        for(int x=0;x<240;x++){
            if(x<x0 || x>=x0+a)continue;
            int sx=(int64_t)(x-x0)*w/a;
            const unsigned char *s=p+channels*(sy*w+sx);
            frame.pixels[y][x]=(channels==4 && !s[3]) ? 0 :
                ((s[0]&248)<<8)|((s[1]&252)<<3)|(s[2]>>3);
        }
    }
    return fwrite(&frame,sizeof frame,1,stdout)==1;
}
static int wall_decode(int gallery) {
    char signature[6];
    if(pread(0,signature,6,0)!=6)return 1;
    if(memcmp(signature,"GIF87a",6) && memcmp(signature,"GIF89a",6)){
        if(gallery)return 1;
        int w,h;
        unsigned char *p=load_picture(&w,&h,8192,8192);
        return !p || !wall_write(p,w,h,3,0,0) || fflush(stdout);
    }
    struct stat st;
    if(fstat(0,&st) || !S_ISREG(st.st_mode) || st.st_size<13 || st.st_size>(16<<20))return 1;
    unsigned char *data=malloc(st.st_size);
    if(!data || fread(data,1,st.st_size,stdin)!=(size_t)st.st_size)return 1;
    // Keep just the canvas and one restore frame. The socket provides backpressure
    // when the gallery is paused. Only cached wallpaper files have a frame limit.
    static stbi__gif g;
    unsigned char *saved=NULL;
    for(;;){
        stbi__context input;
        stbi__start_mem(&input,data,st.st_size);
        int comp;
        for(int i=0;;i++){
            if(gallery)alarm(5);
            unsigned char *p=stbi__gif_load_next(&input,&g,&comp,4,i?saved:NULL);
            if(!p)return 1;
            if(p==(unsigned char *)&input){
                if(!gallery || i<=1)return !i || fflush(stdout);
                STBI_FREE(g.out);
                memset(&g,0,sizeof g);
                break;
            }
            if(!gallery && i>=WALL_MAX)return 2;
            if(gallery)alarm(0);
            if(!wall_write(p,g.w,g.h,4,g.delay,gallery) || (gallery && fflush(stdout)))return 1;
            if((g.eflags&0x1c)!=0x0c || !i){
                size_t size=(size_t)g.w*g.h*4;
                if(!saved && !(saved=malloc(size)))return 1;
                if((g.eflags&0x1c)==0x0c)memset(saved,0,size);
                else memcpy(saved,p,size);
            }
        }
    }
}
