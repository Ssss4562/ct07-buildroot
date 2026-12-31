#pragma once
enum { MOTION_JUMP, MOTION_LIVE, MOTION_SHINE, MOTION_OFF, MOTION_COUNT };
static const char *const motion_names[MOTION_COUNT]={
    "Прыжок","Живые иконки","Блик","Без анимации"
};
static const char *const motion_ids[MOTION_COUNT]={"jump","live","shine","off"};
static int icon_mode=MOTION_JUMP;
static void load_motion(const char *id){
    // The old binary switch did not select a style. Start with the classic jump.
    icon_mode=MOTION_JUMP;
    for(int i=0;i<MOTION_COUNT;i++)
        if(!strcmp(id,motion_ids[i]))icon_mode=i;
}
enum { ICON_MS=760 };
static int theme_icon(int idx){
    return nth_v3() && idx>=0 && idx<9 && (nth.mask & (1u<<idx));
}
static int icon_duration(int idx,int style){
    if(style==MOTION_OFF)return 0;
    if(style==MOTION_JUMP)return 320;
    if(style==MOTION_SHINE)return 360;
    if(!theme_icon(idx))return ICON_MS;
    unsigned n=nth_first[idx+1]-nth_first[idx];
    if(n<2)return idx==3?ICON_MS:0;
    int duration=0;
    for(unsigned i=nth_first[idx];i<nth_first[idx+1];i++)duration+=nth_frames[i].ms;
    return duration;
}
static int icon_phase(int ms){
    if(ms<=0 || ms>=ICON_MS)return 0;
    int step=ms*22/ICON_MS;
    return step<=10?step:21-step;
}
// Some themes provide only a still wrench. Turn it a little around its centre.
// Bilinear sampling uses premultiplied colours to avoid outlines on dark themes.
static void turn_tool(const unsigned char *rgba,int size,int cx,int cy,int phase){
    static const int cosine[]={256,256,255,254,252,250,247,244,241,237,232};
    static const int sine[]={0,11,22,33,44,55,66,77,88,98,108};
    int c=cosine[phase],s=sine[phase];
    for(int y=-30;y<30;y++)for(int x=-30;x<30;x++){
        int u=((2*x+1)*c+(2*y+1)*s)*size/116+(size-1)*128;
        int v=((2*y+1)*c-(2*x+1)*s)*size/116+(size-1)*128;
        int a=0,r=0,g=0,b=0;
        for(int j=0;j<2;j++)for(int i=0;i<2;i++){
            int px=(u>>8)+i,py=(v>>8)+j;
            if(px<0||px>=size||py<0||py>=size)continue;
            const unsigned char *p=rgba+4*(py*size+px);
            int w=((i?u&255:256-(u&255))*(j?v&255:256-(v&255))>>8)*p[3];
            a+=w;r+=p[0]*w;g+=p[1]*w;b+=p[2]*w;
        }
        if(a)dot(cx+x,cy+y,(r/a<<16)|(g/a<<8)|(b/a),a>>8);
    }
}
static void shine_icon(int idx,int cx,int cy,int ms){
    const unsigned char *src=theme_icon(idx)?&nth.icons[idx][0][0][0]:icons64+idx*64*64*4;
    int n=theme_icon(idx)?50:64;
    int size=theme_icon(idx)?56:64;
    if(ms<200)size-=(200-ms)*(200-ms)*9/40000;
    for(int y=0;y<size;y++)for(int x=0;x<size;x++){
        const unsigned char *p=src+4*(y*n/size*n+x*n/size);
        if(!p[3])continue;
        unsigned c=(p[0]<<16)|(p[1]<<8)|p[2];
        int glow=13-abs(x+y/2+14-ms/3);
        if(glow>0)c=mix(c,WHITE,glow*9);
        dot(cx+x-size/2,cy+y-size/2,c,p[3]);
    }
}
static void focus_icon(int idx,int cx,int cy,int ms,int style){
    if(style==MOTION_OFF){menu_icon(idx,cx,cy,54);return;}
    if(style==MOTION_JUMP){
        int rise=pulse && ms>=0 && ms<320 ? (160-abs(160-ms))/28 : 0;
        menu_icon(idx,cx,cy-rise,64);
        return;
    }
    if(style==MOTION_SHINE){
        if(ms>=0 && ms<360)shine_icon(idx,cx,cy,ms);
        else menu_icon(idx,cx,cy,64);
        return;
    }
    if(theme_icon(idx)){
        unsigned first=nth_first[idx],end=nth_first[idx+1];
        if(end-first<2 && idx==3 && ms>0 && ms<ICON_MS){
            const unsigned char *src=end>first?&nth_frames[first].rgba[0][0][0]:&nth.icons[idx][0][0][0];
            turn_tool(src,end>first?58:50,cx,cy,icon_phase(ms));return;
        }
        if(first==end){menu_icon(idx,cx,cy,64);return;}
        while(first+1<end && ms>=(int)nth_frames[first].ms){
            ms-=nth_frames[first].ms;first++;
        }
        sprite(&nth_frames[first].rgba[0][0][0],cx,cy,58);
        return;
    }
    int step=icon_phase(ms);
    if(!step){icon(idx,cx,cy,64);return;}
    static unsigned char rgba[64*64*4];
    memcpy(rgba,icons64+idx*sizeof rgba,sizeof rgba);
    const unsigned char *p=icon_spans+icon_pose[idx][step-1];
    while(p[2]){
        unsigned offset=p[0]+256*p[1],bytes=4*p[2];
        memcpy(rgba+4*offset,p+3,bytes);
        p+=3+bytes;
    }
    sprite(rgba,cx,cy,64);
}

// Preview uses exactly the same artwork, frame timing and mode as the grid.
static const int preview_icons[]={0,3,8};
static void motion_picker(int ms){
    header(tr("Анимация иконок"),0);
    box(4,52,232,75,0x061d47,128);
    for(int i=0;i<3;i++)focus_icon(preview_icons[i],44+76*i,92,ms,sel);
    for(int i=0;i<MOTION_COUNT;i++){
        int y=131+i*39;
        if(i==sel)selection(4,y,232,38,0);
        unsigned ink=i==sel?INK:WHITE;
        char key[2]={'1'+i,0};
        text(13,y+25,0,ink,key);
        text(34,y+25,1,ink,tr(motion_names[i]));
        if(i==icon_mode){
            box(209,y+13,12,12,ink,255);
            box(211,y+15,8,8,0x24b884,255);
        }
    }
    soft(tr("Повтор"),tr("Выбрать"),tr("Назад"));
}
