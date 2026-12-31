#pragma once
static int animate_icons=1;
enum { ICON_MS=760 };
static int theme_icon(int idx){
    return nth_v3() && idx>=0 && idx<9 && (nth.mask & (1u<<idx));
}
static int icon_duration(int idx){
    if(!animate_icons)return 0;
    if(!theme_icon(idx))return ICON_MS;
    unsigned n=nth_first[idx+1]-nth_first[idx];
    if(n<2)return idx==3?ICON_MS:0;
    int duration=0;
    for(unsigned i=nth_first[idx];i<nth_first[idx+1];i++)duration+=nth_frames[i].ms;
    return duration;
}
static int icon_phase(int idx,int ms){
    if(!animate_icons || ms<=0 || ms>=ICON_MS)return 0;
    // Two tooth pitches in one direction. All other actions settle back to rest.
    if(idx==3)return (ms*20/ICON_MS)%10;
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
static void focus_icon(int idx,int cx,int cy,int ms){
    if(!animate_icons){menu_icon(idx,cx,cy,54);return;}
    if(theme_icon(idx)){
        unsigned first=nth_first[idx],end=nth_first[idx+1];
        if(end-first<2 && idx==3 && ms>0 && ms<ICON_MS){
            const unsigned char *src=end>first?&nth_frames[first].rgba[0][0][0]:&nth.icons[idx][0][0][0];
            turn_tool(src,end>first?58:50,cx,cy,icon_phase(0,ms));return;
        }
        if(first==end){menu_icon(idx,cx,cy,64);return;}
        while(first+1<end && ms>=(int)nth_frames[first].ms){
            ms-=nth_frames[first].ms;first++;
        }
        sprite(&nth_frames[first].rgba[0][0][0],cx,cy,58);
        return;
    }
    int step=icon_phase(idx,ms);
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
