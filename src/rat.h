#pragma once
#include <termios.h>
#include "../modem/port.h"
#define RAT_FILE "/run/phone/.sim1-network"
static int rat_checked,rat_request,rat_background,rat_operator;
static int rat_read(int fd){
    char b[1024],*s;
    int mode;
    if(at(fd,"AT+ERAT?\r",b,sizeof b,2000)||(s=strstr(b,"+ERAT:"))==NULL||
       sscanf(s,"+ERAT: %*d,%*d,%d",&mode)!=1)return 0;
    return mode==2||mode==6?mode:0;
}
static int rat_set(int fd,int requested){
    int current=rat_read(fd);
    if(!requested||!current||requested==current)return current;
    char b[1024];
    if(requested!=6 && requested!=2)return 0;
    if(at(fd,requested==2?"AT+ERAT=2,0\r":"AT+ERAT=6,0\r",b,sizeof b,12000))return 0;
    return rat_read(fd);
}
static int rat_plmn(void){
    FILE *f=fopen("/run/cell","r");
    int n=0;
    if(f){
        if(fscanf(f,"%*d%*d%*d%6d",&n)!=1)n=0;
        fclose(f);
    }
    return n;
}
// The daemon owns cmd1, both notification ports and the SMS ack channel.
// Use the spare primary command channel in a short-lived child.
static void rat_start(int mode,int automatic){
    if(!real || (!automatic && !physical_key))return;
    if(rat_pid || phone_state || call_pending || update_pid || (mode && pdp>0)){
        if(!automatic)info(tr("Завершите вызов или отключите мобильный интернет"));
        return;
    }
    rat_operator=rat_plmn();
    pid_t p=fork();
    if(!p){
        for(int i=3;i<4096;i++)close(i);
        int fd=open("/dev/radio/pttycmd3",O_RDWR|O_NONBLOCK|O_CLOEXEC|O_NOCTTY);
        struct termios t,old;
        if(fd<0||tcgetattr(fd,&old))_exit(0);
        t=old;cfmakeraw(&t);
        if(tcsetattr(fd,TCSANOW,&t))_exit(0);
        int result=0;
        if(!readnum("/run/call",1) && (!mode||readnum("/run/data",0)<=0))
            result=rat_set(fd,mode);
        tcsetattr(fd,TCSANOW,&old);close(fd);_exit(result);
    }
    if(p<0){if(!automatic)info(tr("Ошибка запуска"));return;}
    rat_pid=p;rat_request=mode;rat_background=automatic;
    if(mode)rat_checked=1;
}
static void rat_done(int status){
    rat_pid=0;
    int mode=WIFEXITED(status)?WEXITSTATUS(status):0;
    int ok=mode && (!rat_request || rat_request==mode);
    if(rat_background){if(!ok)home_notice(tr("Проверьте режим сети SIM1"));return;}
    const char *s=!ok?tr("Не удалось определить режим сети"):
        mode==2?tr("SIM1 · 3G/2G\nLTE выключен"):tr("SIM1 · 4G/3G/2G\nАвтовыбор");
    if(rat_request && ok){
        if(!rat_operator)unlink(RAT_FILE);
        else {
            FILE *f=fopen(RAT_FILE ".new","w");
            if(f){
                fprintf(f,"%d %d\n",mode,rat_operator);
                if(!fflush(f)&&!ferror(f)&&!fsync(fileno(f)))rename(RAT_FILE ".new",RAT_FILE);
                fclose(f);
            }
        }
    }
    if(page==SIM_NETWORK && !phone_state)info(s);else home_notice(s);
}
// Restore an explicit preference only on the same operator, once after registration.
static void rat_restore(void){
    if(rat_checked || !real || !slots[0].online || phone_state || call_pending ||
       rat_pid || pdp>0 || update_pid || (page!=HOME && page!=LOCK))return;
    rat_checked=1;
    FILE *f=fopen(RAT_FILE,"r");
    if(!f)return;
    int mode,plmn;
    if(fscanf(f,"%d %d",&mode,&plmn)==2 && (mode==2||mode==6) &&
       plmn>0 && plmn==rat_plmn())rat_start(mode,1);
    fclose(f);
}
