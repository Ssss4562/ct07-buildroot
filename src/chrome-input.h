#pragma once
static int chrome_retry,chrome_seen;
static void chrome_status(const char *state,int code) {
    int fd=open("/run/ct07-web.status",O_CREAT|O_TRUNC|O_WRONLY|O_CLOEXEC|O_NOFOLLOW,0600);
    if(fd>=0){dprintf(fd,"%s %d %d\n",state,code,chrome_retry);close(fd);}
}
static void chrome_start(void) {
    chrome_seen=chrome_focus=chrome_timeout=0;
    chrome_status("start",0);
    int pair[2];
    if (socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,pair)) {
        info("Ошибка Chromium");
        return;
    }
    int buf=200000;
    setsockopt(pair[1],SOL_SOCKET,SO_SNDBUF,&buf,sizeof buf);
    pid_t parent=getpid(),p=fork();
    if (!p) {
        if (prctl(PR_SET_PDEATHSIG,SIGTERM) || getppid()!=parent || dup2(pair[1],0)<0)
            _exit(125);
        int fd=open("/dev/null",O_WRONLY);
        if (fd<0 || dup2(fd,1)<0 || dup2(fd,2)<0) _exit(125);
        for(int i=3;i<4096;i++)close(i);
        execl(CHROME_DIR "/chrome","chrome",(char *)0);
        _exit(127);
    }
    close(pair[1]);
    if (p<0) {close(pair[0]);info("Мало памяти");return;}
    chrome_fd=pair[0];
    chrome_pid=p;
    chrome_x=chrome_y=120;
    chrome_ready=chrome_slow=0;
    chrome_zoom=0;
    go(CHROMIUM);
    chrome_send(chrome_app?'W':'N',chrome_url);
}
static void chrome_open(const char *url) {
    if (strncmp(url,"https://",8) && strncmp(url,"http://",7)) {
        info("Нужен адрес HTTP или HTTPS");return;
    }
    chrome_retry=chrome_focus=chrome_timeout=0;
    snprintf(chrome_url,sizeof chrome_url,"%s",url);
    if (chrome_fd>=0) {
        chrome_send('N',chrome_url);
        chrome_ready=0;
    } else if (chrome_consent) chrome_start();
    else go(CHROME_CONFIRM);
}
static void chrome_update(void) {
    ssize_t n=recv(chrome_fd,&chrome_frame,sizeof chrome_frame,MSG_DONTWAIT|MSG_TRUNC);
    if (n<0 && (errno==EINTR || errno==EAGAIN))return;
    if(n!=sizeof chrome_frame) {
        unsigned char *msg=(unsigned char *)&chrome_frame;
        if(n==1 && msg[0]=='?' && chrome_app) {
            chrome_timeout=1;
            chrome_ready=0;
            return;
        }
        int app=chrome_app;
        int back_key=n==1 && msg[0]=='B';
        int code=n==2 && msg[0]=='!'?msg[1]:n<0?errno:0;
        int retry=!back_key && !chrome_seen && page==CHROMIUM && chrome_retry<2 && chrome_url[0];
        char saved[sizeof chrome_url];
        if(retry)strcpy(saved,chrome_url);
        chrome_status(back_key?"back":"closed",code);
        chrome_close();
        if (page==EDITOR && depth && stack[depth-1][0]==CHROMIUM)back();
        if(page==CHROMIUM){
            back();
            if(retry){
                chrome_app=app;
                chrome_retry++;
                strcpy(chrome_url,saved);
                chrome_start();
            }else if(!back_key){
                char reason[128];
                snprintf(reason,sizeof reason,"Сбой Chromium (%d). Попробуйте ещё раз.",code);
                info(reason);
            }
        }
        return;
    }
    if(!chrome_seen){chrome_seen=1;chrome_status("frame",0);}
    chrome_frame.url[sizeof chrome_frame.url-1]=0;
    if (!strncmp(chrome_frame.url,"https://",8)||!strncmp(chrome_frame.url,"http://",7))
        strcpy(chrome_url,chrome_frame.url);
    chrome_timeout=0;
    chrome_ready=1;
}
static void chrome_screen(void) {
    if(page==CHROME_CONFIRM) {
        header(chrome_app_name[chrome_app],0);
        selection(4,58,232,215,0);
        center(120,86,1,INK,"Защита ограничена");
        center(120,117,0,INK,"Ядро не поддерживает");
        center(120,138,0,INK,"песочницу Chromium.");
        center(120,171,1,INK,"Не вводите пароли");
        center(120,192,1,INK,"и данные карт.");
        center(120,236,0,INK,"ОК для запуска");
        soft("","Открыть","Назад");
        return;
    }
    header(NULL,0);
    const char *host=strstr(chrome_url,"://");
    host=host?host+3:chrome_url;
    char name[128];
    snprintf(name,sizeof name,"%.*s",(int)strcspn(host,"/?#"),host);
    compact_title(6,42,177,1,WHITE,name);
    right(236,42,0,WHITE,chrome_scale[chrome_zoom]);
    if (!chrome_ready) {
        center(120,124,2,WHITE,chrome_app_name[chrome_app]);
        if (chrome_timeout) {
            center(120,156,1,WHITE,"Сайт не отвечает");
            center(120,184,0,WHITE,"Проверьте сеть");
            if(chrome_app==WEB_TG)center(120,211,0,WHITE,"4 · Сменить Web K/A");
        } else center(120,165,1,WHITE,"Загрузка…");
    } else {
        for(int y=0;y<240;y++)for(int x=0;x<240;x++){
            uint16_t c=chrome_frame.pix[y][x];
            unsigned v=((c&0xf800)<<8)|((c&0x7e0)<<5)|((c&31)<<3);
            fb[y+49][x]=v|((v>>5)&0x070007)|((v>>6)&0x300);
        }
        struct keymouse saved=mouse;
        mouse=(struct keymouse){.visible=1,.x=chrome_x,.y=chrome_y+49,.highlight=chrome_slow};
        if(!chrome_focus)mouse_draw();
        mouse=saved;
    }
    soft("Функции",chrome_timeout?"Повтор":chrome_focus?"Выбор":"Клик","Назад");
}
static void chrome_key(char k) {
    if(k=='e'){home();return;}
    if(page==CHROME_CONFIRM) {
        if(k=='r'){chrome_close();back();}
        else if(k=='o' && physical_key){chrome_consent=1;back();chrome_start();}
        return;
    }
    if(k=='X'){chrome_close();back();return;}
    if(k=='Z'){
        char saved[sizeof chrome_url];strcpy(saved,chrome_url);
        chrome_close();back();chrome_text=1;visit(saved,1);return;
    }
    if(chrome_app){
        if(k=='4' && *web_alt[chrome_app]){
            int alt=chrome_app==WEB_TG ? strstr(chrome_url,"/a/")!=NULL : !strstr(chrome_url,"/forum/");
            chrome_open(alt?web_url[chrome_app]:web_alt[chrome_app]);
            return;
        }
        if(chrome_timeout && (k=='o'||k=='5'||k=='@')){
            chrome_send('N',chrome_url);chrome_timeout=chrome_focus=0;return;
        }
        if(k=='2'||k=='8'||k=='6'){
            chrome_focus=1;
            chrome_send(k=='6'?'F':k=='2'?'K':'J',NULL);return;
        }
        if(chrome_focus && (k=='o'||k=='5')){chrome_send('E',NULL);return;}
        if(strchr("UDLR*#",k))chrome_focus=0;
    }
    if(k=='A'){address();return;}
    if(k=='1'){edit(7);mode=2;return;}
    if(k=='9'){chrome_zoom=(chrome_zoom+1)%4;chrome_send('Z',NULL);return;}
    if(k=='0'){chrome_slow=!chrome_slow;return;}
    if(k=='r'){if(!chrome_ready){chrome_close();back();}else chrome_send('B',NULL);return;}
    if(k=='@'){chrome_send('R',NULL);return;}
    if(k=='*'||k=='#'){chrome_send(k=='*'?'U':'V',NULL);return;}
    if(k=='3'||k=='g'||k=='7'){chrome_send(k=='7'?'D':'E',NULL);return;}
    int step=chrome_slow?2:11;
    int click=k=='o'||k=='5';
    if(!click && !strchr("UDLR2468",k))return;
    chrome_x+=step*((k=='R'||k=='6')-(k=='L'||k=='4'));
    chrome_y+=step*((k=='D'||k=='8')-(k=='U'||k=='2'));
    if (chrome_y<0||chrome_y>239) chrome_send(chrome_y<0?'U':'V',NULL);
    if(chrome_x<0)chrome_x=0;
    if(chrome_x>239)chrome_x=239;
    if(chrome_y<0)chrome_y=0;
    if(chrome_y>239)chrome_y=239;
    unsigned char msg[]={click?'C':'M',chrome_x,chrome_y};
    send(chrome_fd,msg,sizeof msg,MSG_DONTWAIT|MSG_NOSIGNAL);
}
