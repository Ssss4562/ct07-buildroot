#pragma once
#define VPN_PATH CHROME_DIR "/vpn"
#define VPN_PROFILE CHROME_DIR "/profile"
static pid_t vpn_pid;
static int vpn_importing, vpn_stopping, vpn_result=-1;
static char vpn_servers[32][184],vpn_label[210];
static int vpn_count,vpn_selected;
static int vpn_tun(void) {return access("/sys/class/net/ct07vpn",F_OK)==0;}
static void vpn_list(void) {
    vpn_count=vpn_selected=0;
    copy_text(vpn_label, sizeof vpn_label, tr("Выбрать сервер"));
    FILE *f=fopen(VPN_PROFILE,"r");
    if(!f)return;
    char line[200];
    int n=0,selected=0;
    if(fgets(line,sizeof line,f) && sscanf(line,"CT07 %d %d",&n,&selected)==2 &&
       n>0 && n<=32 && selected>=0 && selected<n) {
        for(int i=0;i<n && fgets(line,sizeof line,f);i++){
            if(!strchr(line,'\n'))break;
            line[strcspn(line,"\r\n")]=0;
            snprintf(vpn_servers[i],sizeof vpn_servers[i],"%s%d. %.168s",selected==i?"> ":"",i+1,line);
            vpn_count++;
        }
        if(vpn_count==n){
            vpn_selected=selected;
            snprintf(vpn_label,sizeof vpn_label,tr("Сервер %s"),vpn_servers[selected]+2);
        } else vpn_count=0;
    }
    fclose(f);
}
static int vpn_temp(void) {
    char path[]="/run/ct07-sub.XXXXXX";
    int fd=mkostemp(path,O_CLOEXEC);
    if(fd>=0)unlink(path);
    return fd;
}
static void vpn_start(const char *op,const void *data,size_t len) {
    if (vpn_pid || !physical_key || !real) return;
    if(access(VPN_PATH,X_OK) || access(CHROME_DIR "/sing-box",X_OK)){
        info(tr("Нет компонентов VPN"));return;
    }
    int importing=strcmp(op,"run")!=0,qr=!strcmp(op,"qr");
    if(!importing && access(VPN_PROFILE,R_OK)){
        info(tr("Сначала добавьте профиль VLESS"));return;
    }
    int input=data?vpn_temp():open("/dev/null",O_RDONLY|O_CLOEXEC);
    int output=qr?vpn_temp():open("/dev/null",O_WRONLY|O_CLOEXEC);
    if(input<0 || output<0 || (data && (write(input,data,len)!=(ssize_t)len || lseek(input,0,SEEK_SET)<0))){
        if(input>=0)close(input);
        if(output>=0)close(output);
        info(tr("Нет памяти"));return;
    }
    pid_t parent=getpid(),pid=fork();
    if(!pid) {
        if(prctl(PR_SET_PDEATHSIG,SIGTERM) || getppid()!=parent)_exit(1);
        int f=open("/dev/null",O_RDWR);
        if(f<0 || dup2(input,0)<0 || dup2(output,1)<0 || dup2(f,2)<0)_exit(1);
        for (int i=3;i<4096;i++)close(i);
        execl(VPN_PATH,"vpn",op,(char *)0);
        _exit(1);
    }
    close(input);
    if(qr && pid>0)vpn_result=output;
    else close(output);
    if (pid<0){info(tr("Сбой запуска VPN"));return;}
    vpn_pid=pid;
    vpn_importing=importing;
    vpn_stopping=0;
}
static void vpn_finished(int status) {
    vpn_pid=0;
    int code=WIFEXITED(status)?WEXITSTATUS(status):1;
    if(vpn_result>=0){
        char result[sizeof clipboard]={0};
        if(page==HAPP){
            if(!code && pread(vpn_result,result,sizeof result-1,0)>0 && clip_set(result)){
                sel=3;
                info(tr("QR в буфере. Выберите «Из буфера» для импорта."));
            }else info(tr("QR не распознан. Нужна ссылка HTTPS или VLESS."));
        }
        explicit_bzero(result,sizeof result);
        close(vpn_result);
        vpn_result=-1;
    }else if (page==HAPP && !vpn_stopping){
        vpn_list();
        info(vpn_importing && !code ? tr("Профиль сохранён") :
             code==2 ? tr("Нет VLESS с TLS или Reality") :
             code==3 ? tr("Проверьте сеть и DNS") :
             code==4 ? tr("Ошибка записи") :
             code==5 ? tr("Проверьте настройки профиля") :
             code==7 ? tr("Не удалось загрузить подписку HTTPS") :
             code==8 ? tr("Нет подписки HTTPS") : tr("Туннель остановлен"));
    }
    vpn_stopping=vpn_importing=0;
}
