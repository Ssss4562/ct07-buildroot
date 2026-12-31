#pragma once
// Read-only diagnostics for this device. No target, packet capture or network probes.
#include <dirent.h>
#include <stdarg.h>

enum { TOOL_WIFI, TOOL_RF, TOOL_USB, TOOL_NET, TOOL_TCP, TOOL_COUNT };
static struct {
    int tab, paused, offset, rows, signal[50], samples;
    int64_t next, measured;
    unsigned long long rx, tx;
    char row[64][120];
} tools_ui;

static void tool_line(const char *format, ...) __attribute__((format(printf,1,2)));
static void tool_line(const char *format, ...) {
    if (tools_ui.rows>=64) return;
    va_list args;
    va_start(args,format);
    vsnprintf(tools_ui.row[tools_ui.rows++],sizeof tools_ui.row[0],format,args);
    va_end(args);
}
static int tool_channel(int freq) {
    if (freq==2484) return 14;
    if (freq>=2412 && freq<=2472 && !((freq-2407)%5)) return (freq-2407)/5;
    if (freq>=5005 && freq<=5895 && !(freq%5)) return (freq-5000)/5;
    return 0;
}
static int tool_counter(const char *path,unsigned long long *n) {
    FILE *f=fopen(path,"r");
    if(!f)return 0;
    int ok=fscanf(f,"%llu",n)==1;
    fclose(f);
    return ok;
}
static void tool_wifi(void) {
    char data[512],ip[INET_ADDRSTRLEN];
    int signal=0,frequency=0,speed=0;
    int linked=real && readnum("/sys/class/net/wlan0/carrier",0)==1;
    if(linked && wifi_request("SIGNAL_POLL",data,sizeof data,55)){
        char *rest=data,*line;
        while((line=strsep(&rest,"\n"))){
            if(sscanf(line,"RSSI=%d",&signal)==1)continue;
            if(sscanf(line,"FREQUENCY=%d",&frequency)==1)continue;
            sscanf(line,"LINKSPEED=%d",&speed);
        }
    }
    if(signal>=0 || signal < -127)signal=0;
    if(tools_ui.samples==50){
        memmove(tools_ui.signal,tools_ui.signal+1,49*sizeof(int));
        tools_ui.samples--;
    }
    tools_ui.signal[tools_ui.samples++]=signal;
    if(signal)tool_line("RSSI   %d dBm",signal);
    else tool_line("%s",linked?tr("RSSI недоступен"):tr("Нет подключения"));
    int channel=tool_channel(frequency);
    if(channel) tool_line(tr("%d МГц   Канал %d"),frequency,channel);
    else tool_line(tr("Частота   —"));
    if(speed>0)tool_line(tr("Связь   %d Мбит/с"),speed);
    else tool_line(tr("Скорость   —"));
    tool_line("IP   %s",linked && wlan_address(ip)?ip:"—");
    unsigned long long rx,tx;
    if(linked && tool_counter("/sys/class/net/wlan0/statistics/rx_bytes",&rx)
              && tool_counter("/sys/class/net/wlan0/statistics/tx_bytes",&tx)){
        int64_t dt=tick-tools_ui.measured;
        if(tools_ui.measured && dt>0 && rx>=tools_ui.rx && tx>=tools_ui.tx)
            tool_line(tr("↓ %.1f  ↑ %.1f КиБ/с"),(rx-tools_ui.rx)*1000.0/dt/1024,(tx-tools_ui.tx)*1000.0/dt/1024);
        else tool_line(tr("Счётчики   …"));
        tools_ui.rx=rx;tools_ui.tx=tx;tools_ui.measured=tick;
    }else tools_ui.measured=0;
}
static void tool_radio(void) {
    if(real)cellular();
    for(int i=0;i<2;i++){
        const struct sim_slot *s=&slots[i];
        tool_line("SIM%d   %s",i+1,*s->network?s->network:"—");
        if(s->card==1 && s->csq>=0 && s->csq<=31)
            tool_line("CSQ   %d / 31",s->csq);
        else tool_line("CSQ   —");
    }
    if(fm_fd>=0 && fm_ready){
        tool_line(tr("FM   %d.%d МГц"),radio_fm.freq/10,radio_fm.freq%10);
        tool_line("FM RSSI   %d",radio_fm.rssi);
    }else tool_line(tr("FM   выключено"));
}
static void tool_usb(void) {
    int state=readnum("/sys/class/switch/otg_state/state",-1);
    if(state>=0)tool_line("OTG   %s",state?tr("активен"):tr("неактивен"));
    else tool_line(tr("OTG   нет статуса"));
    DIR *dir=opendir("/sys/bus/usb/devices");
    if(!dir){tool_line(tr("USB недоступен"));return;}
    int total=0;
    struct dirent *de;
    while((de=readdir(dir))){
        const char *id=de->d_name;
        if(*id<'0'||*id>'9'||!strchr(id,'-')||strchr(id,':')||strlen(id)>48)continue;
        int fd=openat(dirfd(dir),id,O_RDONLY|O_DIRECTORY|O_CLOEXEC);
        if(fd<0)continue;
        char vid[6]={0},pid[6]={0};
        int v=openat(fd,"idVendor",O_RDONLY|O_CLOEXEC);
        int p=openat(fd,"idProduct",O_RDONLY|O_CLOEXEC);
        int valid=v>=0 && p>=0 && read(v,vid,4)==4 && read(p,pid,4)==4;
        if(v>=0)close(v);
        if(p>=0)close(p);
        if(!valid){close(fd);continue;}
        total++;
        tool_line("USB %s   %s:%s",id,vid,pid);
        DIR *dev=fdopendir(fd);
        if(!dev){close(fd);continue;}
        struct dirent *iface;
        int bound=0;
        while((iface=readdir(dev))){
            if(!strchr(iface->d_name,':'))continue;
            char file[280],link[256];
            snprintf(file,sizeof file,"%s/driver",iface->d_name);
            ssize_t n=readlinkat(fd,file,link,sizeof link-1);
            if(n<=0)continue;
            link[n]=0;
            char *driver=strrchr(link,'/');
            tool_line(tr("Драйвер   %s"),driver?driver+1:link);
            bound++;
        }
        closedir(dev);
        if(!bound)tool_line(tr("Нет драйвера"));
    }
    closedir(dir);
    if(!total){
        tool_line(tr("Устройств нет"));
        tool_line(tr("Подключите адаптер"));
        tool_line(tr("через кабель OTG"));
    }
}
static void tool_interfaces(void) {
    DIR *dir=opendir("/sys/class/net");
    if(!dir){tool_line(tr("Нет данных"));return;}
    int fd=socket(AF_INET,SOCK_DGRAM|SOCK_CLOEXEC,0);
    struct dirent *de;
    while(fd>=0 && (de=readdir(dir))){
        const char *name=de->d_name;
        if(*name=='.'||strlen(name)>=IFNAMSIZ||!strcmp(name,"lo"))continue;
        struct ifreq req={0};
        if (!copy_text(req.ifr_name, sizeof req.ifr_name, name)) continue;
        char file[48],ip[INET_ADDRSTRLEN]="—";
        snprintf(file,sizeof file,"%.15s/phy80211",name);
        int wireless=!faccessat(dirfd(dir),file,F_OK,0);
        if(ioctl(fd,SIOCGIFFLAGS,&req)<0 || (!(req.ifr_flags&IFF_UP)&&!wireless))continue;
        if(ioctl(fd,SIOCGIFADDR,&req)==0){
            struct sockaddr_in addr;
            memcpy(&addr,&req.ifr_addr,sizeof addr);
            inet_ntop(AF_INET,&addr.sin_addr,ip,sizeof ip);
        }
        tool_line("%s%s   %s",wireless?"Wi-Fi ":"",name,ip);
    }
    if(fd>=0)close(fd);
    closedir(dir);
    if(!tools_ui.rows)tool_line(tr("Нет интерфейсов"));
}
static int tool_port(const char *line) {
    unsigned port,state;
    char addr[33];
    if(sscanf(line," %*d: %32[0-9A-Fa-f]:%x %*s %x",addr,&port,&state)!=3 ||
       state!=10 || port>65535)return 0;
    int ipv6=strlen(addr)==32;
    int local=ipv6?!strcmp(addr,"00000000000000000000000001000000"):
        strlen(addr)==8 && !strcasecmp(addr+6,"7F");
    int all=strspn(addr,"0")==strlen(addr);
    tool_line("TCP%s %u  %s",ipv6?"6":"4",port,local?tr("локально"):all?tr("все адреса"):tr("один адрес"));
    return 1;
}
static void tool_ports(void) {
    int read_ok=0;
    for(int i=0;i<2;i++){
        FILE *f=fopen(i?"/proc/net/tcp6":"/proc/net/tcp","r");
        if(!f)continue;
        char line[512];
        while(fgets(line,sizeof line,f))tool_port(line);
        if(!ferror(f))read_ok=1;
        fclose(f);
    }
    if(!tools_ui.rows)tool_line("%s",read_ok?tr("Нет слушающих TCP"):tr("Нет данных"));
}
static int tool_visible(void){return tools_ui.tab==TOOL_WIFI?5:7;}
static void tool_sample(void) {
    tools_ui.rows=0;
    switch(tools_ui.tab){
    case TOOL_WIFI: tool_wifi();break;
    case TOOL_RF: tool_radio();break;
    case TOOL_USB: tool_usb();break;
    case TOOL_NET: tool_interfaces();break;
    case TOOL_TCP: tool_ports();break;
    }
    int last=tools_ui.rows-tool_visible();
    if(tools_ui.offset>last)tools_ui.offset=last>0?last:0;
    tools_ui.next=tick+1000;
}
static void tool_open(int tab) {
    memset(&tools_ui,0,sizeof tools_ui);
    tools_ui.tab=tab;
    tool_sample();
}
static void tool_screen(void){
    const char *tabs[]={"Wi-Fi",tr("Радио"),"OTG",tr("Сеть"),"TCP"};
    const char *titles[]={tr("Мультитул"),tr("Сигнал SIM и FM"),tr("USB-устройства"),tr("Интерфейсы"),tr("Порты телефона")};
    header(titles[tools_ui.tab],tools_ui.tab+1);
    for(int i=0;i<TOOL_COUNT;i++){
        if(i==tools_ui.tab)selection(2+i*47,52,46,26,0);
        center(25+i*47,70,0,i==tools_ui.tab?INK:WHITE,tabs[i]);
    }
    box(4,83,232,201,0x07172e,212);
    for(int i=0;i<tool_visible() && i+tools_ui.offset<tools_ui.rows;i++)
        compact_title(12,106+i*28,215,1,i==0?0x88edff:WHITE,tools_ui.row[i+tools_ui.offset]);
    if(tools_ui.tab==TOOL_WIFI){
        for(int j=0;j<3;j++)box(18,231+j*22,202,1,0x859ecb,85);
        for(int i=0;i<tools_ui.samples;i++){
            int v=tools_ui.signal[i],h=(v+100)*2/3;
            if(!v)continue;
            if(h<2)h=2;
            if(h>48)h=48;
            box(18+4*i,276-h,3,h,v>=-65?0x45e6bb:0xffc868,255);
        }
    }
    if(tools_ui.rows>tool_visible()){
        int h=184*tool_visible()/tools_ui.rows;
        box(231,91+184*tools_ui.offset/tools_ui.rows,3,h,0x88edff,255);
    }
    soft(tr("Далее"),tools_ui.paused?tr("Пуск"):tr("Пауза"),tr("Назад"));
}

static void tool_key(char k) {
    if(k=='r')back();
    else if(k=='e')home();
    else if(k=='R'||k=='l'||k=='L')tool_open((tools_ui.tab+TOOL_COUNT+(k=='L'?-1:1))%TOOL_COUNT);
    else if(k>='1' && k<'1'+TOOL_COUNT)tool_open(k-'1');
    else if(k=='D' && tools_ui.offset+tool_visible()<tools_ui.rows)tools_ui.offset++;
    else if(k=='U' && tools_ui.offset>0)tools_ui.offset--;
    else if(k=='o'){
        tools_ui.paused=!tools_ui.paused;
        if(!tools_ui.paused){tools_ui.measured=0;tool_sample();}
    }
}
