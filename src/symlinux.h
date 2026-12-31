#pragma once
#include <sys/utsname.h>
#include <sys/sysinfo.h>
#ifndef SYM_DEVICE
#define SYM_DEVICE "../devices/ct07/device.h"
#endif
#include SYM_DEVICE
#define SYM_VERSION "0.5.0"
static int about_tab;
static pid_t update_pid;
static pid_t rat_pid;
static int update_op, update_restart;
static char update_status[192]="Готово к проверке";
static const char *const update_names[]={"Проверить версию","Скачать и установить","Из файла .ota","Откатить обновление"};
static const char *const update_ops[]={"check","install","local","rollback"};
static int task_parked(void);
static int client_resume(int);
static int task_can_close(void);
static void press(char);
static void tasks_items(void);
static void task_open(void);
static void task_select(void);
static void system_select(void);
static void system_key(char);
static void update_read(void);
static void task_drop(int);
static int task_supported(void);
static int task_event(char,int);
static int task_timeout(void);
static int64_t task_due;
static int missed;
static int64_t toast_end;
static char toast_text[100];
static void home_notice(const char *s) {
    snprintf(toast_text,sizeof toast_text,"%s",s);
    toast_end=-1;
}
// An S assembled from 11 softly rounded keys, lit in typing order.
static void sym_logo(int cx,int cy,int step,int time_ms){
    static const unsigned char keys[][2]={{2,0},{1,0},{0,0},{0,1},{0,2},{1,2},{2,2},{2,3},{2,4},{1,4},{0,4}};
    for(int i=0;i<11;i++){
        int phase=time_ms-38*i;
        if(phase<0)continue;
        int x=cx+((int)keys[i][0]-1)*step,y=cy+((int)keys[i][1]-2)*step;
        int r=(step-2)/2;
        unsigned c=mix(0x8af8ed,0x6298ff,i*25);
        for(int v=-r;v<=r;v++)for(int u=-r;u<=r;u++){
            int a=abs(u)+abs(v);
            int alpha=a>2*r-1?0:a==2*r-1?155:255;
            dot(x+u,y+v,mix(c,WHITE,(r-v)*6),alpha*(phase>100?100:phase)/100);
        }
    }
}
static void sym_boot(int t){
    t=t<0?0:t>1350?1350:t;
    for(int y=0;y<320;y++)box(0,y,240,1,mix(0x061128,0x123260,(160-abs(160-y))*3/2),255);
    sym_logo(120,121,16,t);
    if(t>300)center(120,204,4,WHITE,"SymLinux");
    if(t>520)center(120,229,0,0xa4caef,DEVICE_NAME);
    box(82,264,76,2,WHITE,38);
    box(82,264,t*76/1350,2,0x81f2e3,250);
}
static void sym_about(void){
    struct utsname u={0}; struct sysinfo si={0};
    uname(&u);sysinfo(&si);
    char b[96];
    header("Об устройстве",about_tab+1);
    box(5,54,230,230,0x061632,234);
    if(!about_tab){
        sym_logo(120,93,12,900);
        center(120,151,3,WHITE,"SymLinux " SYM_VERSION);
        center(120,180,1,0x89ebe4,DEVICE_NAME);
        center(120,206,1,WHITE,DEVICE_SOC);
        snprintf(b,sizeof b,"%ld МБ ОЗУ   ·   %ld CPU",(long)((unsigned long long)si.totalram*si.mem_unit>>20),sysconf(_SC_NPROCESSORS_CONF));
        center(120,231,0,WHITE,b);
    }else{
        center(120,85,2,0x89ebe4,"Система");
        snprintf(b,sizeof b,"Linux %.20s",u.release);
        center(120,114,1,WHITE,b);
        center(120,139,0,WHITE,DEVICE_OTA?"Buildroot 2026.02.3":u.machine);
        snprintf(b,sizeof b,"В работе %ld ч %02ld мин",si.uptime/3600,si.uptime/60%60);
        center(120,169,0,WHITE,b);
        if(charge>=0)snprintf(b,sizeof b,"Батарея %d%% %s",charge,charging?"· USB":"");else strcpy(b,"Питание от сети");
        center(120,195,0,WHITE,b);
        struct statvfs sp;
        if(!statvfs("/usr",&sp)){
            snprintf(b,sizeof b,"Свободно %llu МБ",(unsigned long long)sp.f_bavail*sp.f_frsize>>20);
            center(120,220,0,WHITE,b);
        }
    }
    center(120,266,0,0x89ebe4,about_tab?"←  Система   2/2  →":"←  Телефон   1/2  →");
    soft("","ОК","Назад");
}
// The highlight travels over the opaque part of the icon. The center stays fixed.
static void focus_icon(int idx,int cx,int cy,int ms){
    int n=nth_v3()?56:64;
    const unsigned char *src=nth_v3() && idx<9 && (nth.mask&(1u<<idx))?&nth.icons[idx][0][0][0]:NULL;
    if(!src)n=64;
    int size=ms>=0&&ms<200?n-(200-ms)*(200-ms)*9/40000:n;
    for(int y=0;y<size;y++)for(int x=0;x<size;x++){
        const unsigned char *p=src?src+4*((y*50/size)*50+x*50/size):
            icons64+4*(idx*4096+y*64/size*64+x*64/size);
        if(!p[3])continue;
        unsigned c=(p[0]<<16)|(p[1]<<8)|p[2];
        if(ms>=0&&ms<360){
            int glow=13-abs(x+y/2+14-ms/3);
            if(glow>0)c=mix(c,WHITE,glow*9);
        }
        dot(cx+x-size/2,cy+y-size/2,c,p[3]);
    }
}
static void update_screen(int confirm){
    header(confirm?"Подтверждение":"Обновление",0);
    box(5,54,230,230,0x061632,235);
    center(120,86,1,0x89ebe4,confirm?update_names[update_op]:"SymLinux " SYM_VERSION);
    const char *msg=update_status;
    if(confirm)msg=update_op==3?"Вернуть предыдущую версию программ?":
        update_op==2?"Открыть SymLinux-CT07.ota из E:/Downloads или корня карты F?":
        "Скачать подписанный пакет с GitHub и установить его на диск C?";
    wrap(msg,121,1,204,212,WHITE);
    center(120,256,0,0xaed5ff,confirm?"Личные файлы сохранятся":update_pid?"Можно выйти на рабочий стол":"");
    soft("",confirm?"Да":"ОК",confirm?"Отмена":"Назад");
}
