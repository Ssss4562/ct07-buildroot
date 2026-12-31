#pragma once
enum wallpaper_target { DESKTOP_PAPER, SLEEP_PAPER, BOOT_PAPER };
enum { ORIGINAL, ORBIT, STARS, WAVES, CUSTOM, DISABLED, STYLE_COUNT };
static int saver_style[3], wall_target;
static const char *const paper_path[]={WALL_PATH,WALL_PATH ".sleep",WALL_PATH ".boot"};
static const char *const paper_tmp[]={WALL_PATH ".new",WALL_PATH ".sleep.new",WALL_PATH ".boot.new"};
static const char *const paper_label[]={"Обои","Заставка сна","При включении"};
static int style_target(void){return page==INTRO_STYLE ? BOOT_PAPER : SLEEP_PAPER;}
static void style_items(void){
    static const char *const names[]={"Часы","Орбита","Звёздный полёт","Волны","Фото или GIF…","Выключить"};
    title=tr(paper_label[style_target()]);
    for(int i=0;i<STYLE_COUNT;i++)
        labels[count++]=page==INTRO_STYLE && !i ? "SymLinux" : tr(names[i]);
}

static int preview_target,preview_style;
static int64_t preview_start;

// A quarter circle in 3-degree steps, scaled by 256.
static int arc(int step,int r){
    static const short q[]={0,13,27,40,53,66,79,92,104,116,128,139,150,161,171,181,
                            190,199,207,215,222,228,234,239,243,247,250,253,255,256,256};
    step=(step%120+120)%120;
    if(step>=60){r=-r;step-=60;}
    return q[step>30?60-step:step]*r/256;
}
static int smooth_arc(int phase,int r){
    int i=phase/256, b=phase%256;
    return (arc(i,r)*(256-abs(b))+arc(i+(b<0?-1:1),r)*abs(b))/256;
}
static void glow(int x,int y,int r,unsigned color){
    for(int v=-r;v<=r;v++)for(int u=-r;u<=r;u++){
        int a=255-(u*u+v*v)*255/(r*r);
        if(a>0)dot(x+u,y+v,color,a);
    }
}
static void orbit(int ms){
    for(int y=0;y<H;y++)box(0,y,W,1,mix(0x030916,0x0b384d,150-abs(y-150)),255);
    for(int i=0;i<120;i+=2){
        int x=120+arc(i,90),y=154-arc(i+30,90);
        glow(x,y,i%10?2:4,i%10?0x277496:0x79ebff);
    }
    for(int j=25;j>=0;j--){
        int i=ms*256/34-j*256;
        glow(120+smooth_arc(i,90),154-smooth_arc(i+30*256,90),j?3:8,mix(WHITE,0x0b384d,j*10));
    }
}
static void starfield(int ms){
    box(0,0,W,H,0x040619,255);
    for(int i=0;i<115;i++){
        int t=(ms/3+347*i)%1200, a=(i*47+(i%13)*7)%120;
        int r=8+t*t/5600;
        int x=120+arc(a,r),y=148-arc(a+30,r);
        if(abs(x-120)<55 && abs(y-151)<32)continue;
        unsigned c=mix(0x161b48,i%3?0xc1ecff:0xf9bdfd,t/4);
        for(int j=0;j<=t/175;j++)dot(x-arc(a,j),y+arc(a+30,j),c,255-j*32);
        if(t>600)glow(x,y,2,c);
    }
}
static void ribbons(int ms){
    for(int y=0;y<H;y++)box(0,y,W,1,mix(0x170c39,0x5b2688,y*3/4),255);
    for(int x=0;x<W;x++){
        for(int j=0;j<3;j++){
            int y=201+24*j+smooth_arc(x*85+ms*6+5376*j,16)+smooth_arc(x*51-ms*4,13);
            unsigned c=j==0?0xff94d3:j==1?0x9586ff:0x57f7ee;
            for(int k=0;k<34;k++)dot(x,y+k,c,235-7*k);
            dot(x,y,WHITE,135);
        }
    }
}
static int custom_frame(int target,int ms){
    static struct wall_frame frame;
    static int owner,idx,count,next,previous,fd=-1;
    if(owner!=target || ms<previous){
        if(fd>=0)close(fd);
        fd=-1;
        idx=count=next=owner=0;
        if(!target)return 0;
        fd=open(paper_path[target],O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
        count=wall_length(fd);
        owner=target;
    }
    previous=ms;
    if(!count)return 0;
    if(ms>=next){
        if(pread(fd,&frame,sizeof frame,idx*sizeof frame)!=sizeof frame){count=0;return 0;}
        idx=(idx+1)%count;
        next=count==1 ? INT32_MAX : ms+(frame.delay<20?100:frame.delay>600000?600000:frame.delay);
    }
    for(int y=0;y<H;y++)for(int x=0;x<W;x++)
        fb[y][x]=wall_color(frame.pixels[y][x]);
    return 1;
}
static void custom_frame_reset(void){custom_frame(0,0);}
static void draw_style(int target,int style,int ms){
    int intro=target==BOOT_PAPER;
    if(ms<0)ms=0;
    if(style==CUSTOM){
        if(custom_frame(target,ms))return;
        style=ORIGINAL;
    }
    if(style==DISABLED){box(0,0,W,H,0,255);return;}
    if(style==ORIGINAL){
        if(intro)sym_boot(ms);
        else {
            box(0,0,W,H,0,255);
            int t=ms/80;
            int x=62+abs(t%232-116),y=50+abs(t%418-209);
            center(x,y,4,0xb5e7ff,clocktext);
            center(x,y+21,0,0x77aac6,datetext);
        }
        return;
    }
    if(style==ORBIT)orbit(ms);
    if(style==STARS)starfield(ms);
    if(style==WAVES)ribbons(ms);
    int y=style==WAVES?116:154;
    if(intro){
        sym_logo(120,y-14,12,ms);
        center(120,y+47,3,WHITE,"SymLinux");
    }else{
        center(120,y,4,WHITE,clocktext);
        center(120,y+24,0,0x9fe5ff,datetext);
    }
}
static void preview_screen(void){
    int ms=(tick-preview_start)%600000;
    draw_style(preview_target,preview_style,ms);
    box(0,292,W,28,0,165);
    center(120,312,1,WHITE,tr("ОК  Выбрать"));
    right(236,312,0,WHITE,tr("Назад"));
}
