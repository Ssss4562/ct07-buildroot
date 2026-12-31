#pragma once
static int music_active(void) {
    return play_fd >= 0 && !progress.video;
}
static int bar_fill(int w) {
    if (progress.length <= 0) return 0;
    if (progress.elapsed >= progress.length) return w;
    return (int)((int64_t)progress.elapsed * w / progress.length);
}
static void compact_title(int x, int y, int max, int font, unsigned color, const char *source) {
    char label[264] = {0};
    const char *s = source;
    size_t used = 0;
    int remaining = max - (width(font, source) > max ? width(font, "…") : 0);
    while (*s) {
        const char *old = s;
        remaining -= glyph(font, &s)->advance;
        if (remaining < 0 || used + (s-old) > sizeof label-5) {
            copy_text(label + used, sizeof label - used, "…");
            break;
        }
        memcpy(label+used, old, s-old);
        used += s-old;
    }
    text(x,y,font,color,label);
}
static void play_symbol(int x,int y,int paused,unsigned color) {
    if (paused) {
        box(x-5,y-7,4,14,color,255);
        box(x+2,y-7,4,14,color,255);
    } else for (int i=-7; i<=7; i++) box(x-5,y+i,13-abs(i)*12/7,1,color,255);
}
static void media_widget(void) {
    int radio = fm_fd >= 0;
    if (!radio && !music_active()) return;
    int y = SE ? 116 : 152;
    unsigned accent = radio ? 0xffc664 : winamp ? 0x8efc70 : 0x69e1ff;
    char buf[64], timer[24];
    for (int j=0;j<70;j++) {
        int inset = j<2 || j>=68 ? 4 : j<4 || j>=66 ? 1 : 0;
        box(7+inset,y+j,226-2*inset,1,mix(0x17314a,0x020915,j*4),228);
    }
    box(12,y,216,1,accent,146);
    box(16,y+11,27,26,accent,40);
    if (radio) {
        for (int i=0;i<5;i++) {
            int h=(int[]){6,13,20,10,6}[i];
            box(19+i*5,y+24-h/2,2,h,accent,255);
        }
        snprintf(buf,sizeof buf,tr("%d,%d МГц"),radio_fm.freq/10,radio_fm.freq%10);
        text(51,y+21,0,accent,radio_fm.recording?"FM   REC":radio_fm.seeking?tr("FM   Поиск"):tr("FM-радио"));
        text(51,y+42,2,WHITE,buf);
        snprintf(timer,sizeof timer,tr("Звук %d/5"),radio_fm.level);
    } else {
        if (!draw_cover(14,y+8,32)) play_symbol(29,y+24,progress.paused,accent);
        text(51,y+21,0,accent,progress.paused?tr("Пауза"):winamp?"WINAMP":tr("Музыка"));
        compact_title(51,y+42,171,1,WHITE,track);
        player_time(timer,sizeof timer,progress.elapsed);
    }
    right(222,y+21,0,0xe6f0ff,timer);
    text(16,y+61,0,0xe2efff,tr("↑ Открыть"));
    box(103,y+54,118,3,WHITE,58);
    if (radio) {
        int f=radio_fm.freq;
        if (fm_valid(f)) box(103+(f-FM_LOW)*115/(FM_HIGH-FM_LOW),y+52,3,7,accent,255);
    } else box(103,y+54,bar_fill(118),3,accent,255);
}
static void amp_digit(int x, int y, int n) {
    static const unsigned bits[] = {63,6,91,79,102,109,125,7,127,111};
    static const int pos[][4] = {{2,0,10,3},{12,2,3,10},{12,15,3,10},
                                   {2,24,10,3},{0,15,3,10},{0,2,3,10},{2,12,10,3}};
    for (int i=0;i<7;i++)
        box(x+pos[i][0],y+pos[i][1],pos[i][2],pos[i][3],
            bits[n]&(1<<i)?0x73ff59:0x0e2b16,255);
}
static void amp_bevel(int x,int y,int w,int h,unsigned fill) {
    box(x,y,w,h,0x090b16,255);
    box(x,y,w-1,h-1,0xb0b8d0,255);
    box(x+1,y+1,w-2,h-2,0x292f46,255);
    box(x+1,y+1,w-3,h-3,fill,255);
}
static void amp_screen(void) {
    int active=music_active(), paused=active && progress.paused;
    unsigned green=0x83fc62, gold=0xffcd66, dark=0x050f0c;
    char b[48];
    header(NULL,0);
    amp_bevel(0,23,240,266,0x323950);
    for (int i=0;i<4;i++) {
        box(7,29+i*3,62,1,gold,210);
        box(170,29+i*3,61,1,gold,210);
    }
    center(120,40,1,0xffe39a,"WINAMP");
    amp_bevel(6,46,228,80,dark);
    int t=active?progress.elapsed/1000:0;
    int mins=t/60%100;
    amp_digit(15,55,mins/10); amp_digit(34,55,mins%10);
    box(53,62,3,3,green,255); box(53,74,3,3,green,255);
    amp_digit(61,55,t/10%6); amp_digit(80,55,t%10);
    if (active) play_symbol(111,69,paused,green);
    else box(106,64,10,10,green,255);
    text(132,65,0,gold,"VOL");
    for (int i=0;i<10;i++)
        box(164+6*i,56,4,9,i<level*2?(i<7?green:gold):0x283b35,255);
    text(131,83,0,shuffle_on?gold:0x97a4a9,"SHUF");
    right(224,83,0,repeat_mode?gold:0x97a4a9,repeat_mode==1?"REP 1":"REP");
    box(14,89,210,1,green,64);
    compact_title(14,110,211,1,green,active?track:tr("ОК   Открыть музыку"));
    box(14,116,210,3,green,54);
    box(14,116,active?bar_fill(210):0,3,gold,255);
    const char *buttons[]={"*","←",!active?tr("ОК"):paused?tr("Пуск"):tr("Пауза"),"→","#"};
    for(int i=0;i<5;i++) {
        int x=(int[]){7,47,87,153,193}[i], w=i==2?64:38;
        amp_bevel(x,130,w,26,i==2?0xffcc61:0xb3bdcc);
        center(x+w/2,148,1,0x131c30,buttons[i]);
    }
    text(10,174,0,0xc4d4ec,"PLAYLIST");
    if (active) {
        player_time(b,sizeof b,progress.length);
        right(229,174,0,gold,b);
        snprintf(b,sizeof b,"%d / %d",queue.index+1,queue.count);
        center(120,174,0,WHITE,b);
    }
    amp_bevel(6,180,228,78,dark);
    if (active) {
        int start = draw_cover(11,185,68) ? 84 : 10;
        int first=queue.index>1?queue.index-1:0;
        if(first+3>queue.count) first=queue.count>3?queue.count-3:0;
        for(int i=first;i<queue.count && i<first+3;i++) {
            int y=184+(i-first)*23;
            if(i==queue.index) box(start,y,229-start,23,0x254986,255);
            snprintf(b,sizeof b,"%02d",i+1);
            right(start+25,y+17,0,gold,b);
            compact_title(start+30,y+17,194-start,0,i==queue.index?WHITE:green,queue.name[i]);
        }
    } else {
        center(120,212,1,green,tr("Выберите трек"));
        center(120,234,0,0xb7c9c5,tr("из памяти или с карты"));
    }
    center(120,277,0,0xffdf98,tr("1 Файлы    2 Повтор    3 Микс"));
    if (!SE && !nth_v3()) box(0,290,240,30,0xd7e6f5,255);
    soft(tr("Функции"),active?(paused?tr("Пуск"):tr("Пауза")):tr("ОК"),active?tr("Сверн."):tr("Назад"));
}

static void amp_key(char k) {
    int ok = k == 'o' || k == 'g';
    if (k == 'e') home();
    else if (k == 'r') back();
    else if (ok || k == '1') browse(10);
    else if (k == '2') repeat_mode = (repeat_mode + 1) % 3;
    else if (k == '3') shuffle_on ^= 1;
}
