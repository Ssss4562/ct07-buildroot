#pragma once
#include "wall-format.h"
// Center crop without stretching. Keep UI and decoding in separate processes.
static int wall_write(const unsigned char *p,int w,int h,int channels,int delay) {
    if(w<1 || h<1 || w>8192 || h>8192)return 0;
    static struct wall_frame frame;
    frame.delay=delay<20?100:delay;
    int cw=w*320>h*240?h*240/320:w;
    int ch=w*320<h*240?w*320/240:h;
    for(int y=0;y<320;y++){
        int sy=(h-ch)/2+y*ch/320;
        for(int x=0;x<240;x++){
            int sx=(w-cw)/2+x*cw/240;
            const unsigned char *s=p+channels*(sy*w+sx);
            frame.pixels[y][x]=(channels==4 && !s[3]) ? 0 :
                ((s[0]&248)<<8)|((s[1]&252)<<3)|(s[2]>>3);
        }
    }
    return fwrite(&frame,sizeof frame,1,stdout)==1;
}
static int wall_decode(void) {
    char signature[6];
    if(pread(0,signature,6,0)!=6)return 1;
    if(memcmp(signature,"GIF87a",6) && memcmp(signature,"GIF89a",6)){
        int w,h;
        unsigned char *p=load_picture(&w,&h,8192,8192);
        return !p || !wall_write(p,w,h,3,0) || fflush(stdout);
    }
    struct stat st;
    if(fstat(0,&st) || !S_ISREG(st.st_mode) || st.st_size<13 || st.st_size>(16<<20))return 1;
    unsigned char *data=malloc(st.st_size);
    if(!data || fread(data,1,st.st_size,stdin)!=(size_t)st.st_size)return 1;
    // Follow the vendored stb GIF compositor's disposal rules, keeping only
    // the current canvas and one restore frame even for long animations.
    stbi__context input;
    static stbi__gif g;
    stbi__start_mem(&input,data,st.st_size);
    unsigned char *saved=NULL;
    int comp;
    for(int i=0;;i++){
        unsigned char *p=stbi__gif_load_next(&input,&g,&comp,4,saved);
        if(!p)return 1;
        if(p==(unsigned char *)&input)return !i || fflush(stdout);
        if(i>=WALL_MAX)return 2;
        if(!wall_write(p,g.w,g.h,4,g.delay))return 1;
        if((g.eflags&0x1c)!=0x0c){
            size_t size=(size_t)g.w*g.h*4;
            if(!saved && !(saved=malloc(size)))return 1;
            memcpy(saved,p,size);
        }
    }
}
