#pragma once
static void client_start(int id){
    int sv[2];
    if(id<0||id>=CLIENT_COUNT||client_fd>=0||!physical_key||!real)return;
    if(client_resume(id))return;
    if(socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,sv)){
        info(tr("Ошибка приложения"));return;
    }
    pid_t parent=getpid(),p=fork();
    if(!p){
        umask(0077);
        if(mkdir(CLIENT_STORE,0700)&&errno!=EEXIST)_exit(1);
        int dir=open(CLIENT_STORE,O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
        if(dir<0||fchown(dir,11015,3003)||fchmod(dir,0700)||fchdir(dir))_exit(1);
        if(dup2(sv[1],0)<0)_exit(1);
        int null=open("/dev/null",O_WRONLY);
        if(null<0||dup2(null,1)<0||dup2(null,2)<0)_exit(1);
        for(int f=3;f<4096;f++)close(f);
        struct rlimit core={0,0};
        if(setrlimit(RLIMIT_CORE,&core)||setgroups(0,NULL)||setgid(3003)||setuid(11015)||
           prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0)||prctl(PR_SET_PDEATHSIG,SIGKILL)||getppid()!=parent)_exit(1);
        clearenv();setenv("HOME",CLIENT_STORE,1);
        execl(pkg_entry(id),"ct07-clients",client_args[id],(char*)NULL);
        _exit(1);
    }
    close(sv[1]);
    if(p<0){close(sv[0]);info(tr("Мало памяти"));return;}
    client_id=id;client_pid=p;client_fd=sv[0];
    go(CLIENTS);
}
static int64_t qms_due;
static void client_update(void){
    char event;
    if(client_id==4 && recv(client_fd,&event,1,MSG_PEEK|MSG_DONTWAIT)==1 && event=='!'){
        if(recv(client_fd,&event,1,MSG_DONTWAIT)==1)client_pending=1;
        return;
    }
    if(reply_sending){
        ssize_t peek=recv(client_fd,&event,1,MSG_PEEK|MSG_DONTWAIT);
        if(peek<0 && (errno==EAGAIN||errno==EINTR))return;
        if(peek==1 && event=='!'){
            char err[256];
            ssize_t len=recv(client_fd,err,sizeof err-1,MSG_DONTWAIT);
            if(len<=0)return;
            err[len]=0;
            reply_sending=0;
            client_mode='T';
            if(page==CLIENTS){
                go(EDITOR);
                info(err+1);
            }else{
                reply_detach();
                explicit_bzero(entry,sizeof entry);
            }
            return;
        }
        reply_detach();
        explicit_bzero(entry,sizeof entry);
    }
    ssize_t n=recv(client_fd,client_data,sizeof client_data-1,MSG_DONTWAIT|MSG_TRUNC);
    if(n<0&&(errno==EAGAIN||errno==EINTR))return;
    if(client_mode=='B' && page==EDITOR && editing==7){
        explicit_bzero(entry,sizeof entry);symbol_page=0;back();
    }
    if(client_mode=='B' && (page==CHROMIUM||page==CHROME_CONFIRM)){
        chrome_close();back();
    }
    if(n<=0||n>=(ssize_t)sizeof client_data||client_data[0]=='X'){
        if(page==EDITOR && editing>=9){explicit_bzero(entry,sizeof entry);back();}
        client_close();
        if(page==CLIENTS){back();if(n<=0)info(tr("Клиент закрылся"));}
        return;
    }
    client_data[n]=0;
    if(client_data[0]=='K' && client_id==0 && client_dir<0){
        if(page==CLIENTS)info(tr("Ответ опубликован"));
        return;
    }
    if(client_dir>=0){
        char notice_text[256];
        int ok=client_data[0]=='K' && client_save_as(client_data+1,notice_text,sizeof notice_text);
        client_cleanup();
        if(client_data[0]=='K'){
            if(page==CLIENTS)info(ok?notice_text:tr("Не удалось сохранить"));
            return;
        }
    }
    client_mode=client_data[0];
    client_count=client_sel=client_top=client_detail=0;
    char *p=client_data+1;
    strsep(&p,"\n");
    while(p&&client_count<160)client_rows[client_count++]=strsep(&p,"\n");
    qms_due=client_id==0 && client_mode=='H' &&
        strncmp(client_data+1,"Найдено",strlen("Найдено")) &&
        strncmp(client_data+1,"Нет совпадений",strlen("Нет совпадений")) &&
        strncmp(client_data+1,"Новая QMS",strlen("Новая QMS")) ? tick+30000 : 0;
    if(client_mode=='D' && client_hit<client_count)client_sel=client_hit;
    if(client_mode=='D'||client_mode=='L')client_hit=0;
    if(client_mode=='B'){
        const char *address=client_data+1;
        if(page==CLIENTS && (client_id==1||client_id==3) && !strncmp(address,"http://127.0.0.1:",17)
                && !strpbrk(address,"@?# ") && strlen(address)<128){
            chrome_open(address);
        }else{client_close();if(page==CLIENTS)back();}
        return;
    }
    if(page==CLIENTS && client_mode && strchr("NCPUGS",client_mode)){
        edit(10);mode=client_mode=='S'?0:(client_mode=='P'||client_mode=='U')?2:4;
    }
}
static int client_lines(int draw){
    int row=0;
    int first=client_detail?client_sel:0;
    int last=client_detail?first+1:client_count;
    for(int i=first;i<last;i++){
        const char *s=client_rows[i];
        while(*s){
            const char *a=s,*space=NULL;
            int w=0;
            while(*s){
                const char *q=s;
                w+=glyph(1,&q)->advance;
                if(w>212){if(space) s=space;break;}
                if(*s==' ')space=q;
                s=q;
            }
            if(s==a)s++;
            if(draw && row>=client_top && row<client_top+10){
                char line[248];
                snprintf(line,sizeof line,"%.*s",(int)(s-a),a);
                text(12,76+21*(row-client_top),1,INK,line);
            }
            row++;
        }
        row++;
    }
    return row;
}
static void client_screen(void){
    header(NULL,0);
    compact_title(6,42,221,1,WHITE,client_mode?client_data+1:tr(client_names[client_id]));
    const char *ok=tr("Открыть");
    if(!client_mode){
        center(120,152,1,WHITE,reply_sending?tr("Отправка фото…"):tr("Загрузка…"));ok="";
    }else if(client_mode=='Q'||client_mode=='Y'||client_mode=='W'){
        box(0,49,240,240,0xffffff,255);
        if(client_count>0 && client_count<=105){
            int z=236/client_count,off=(240-z*client_count)/2;
            for(int y=0;y<client_count;y++)for(int x=0;x<client_count&&client_rows[y][x];x++)
                if(client_rows[y][x]=='1')box(off+x*z,49+off+y*z,z,z,0,255);
        }
        ok=client_mode=='W'?tr("Ввод кода"):"";
    }else if(client_detail||client_mode=='E'||client_mode=='V'||client_mode=='J'){
        selection(4,53,232,230,0);
        int lines=client_lines(1);
        if(lines>10)box(231,55+220*client_top/lines,3,2200/lines+1,0x125d95,255);
        ok=client_mode=='J'?tr("В тему"):client_mode=='V'?"":client_mode=='E'?tr("Назад"):tr("Список");
    }else{
        int first=client_sel>=5?client_sel-4:0;
        for(int i=first;i<first+5&&i<client_count;i++){
            int y=51+47*(i-first);
            int on=i==client_sel;
            if(on)selection(3,y,234,45,0);
            wrap(client_rows[i],y+18,1,213,y+40,on?INK:WHITE);
        }
        if(!client_count)center(120,153,1,WHITE,tr("Список пуст"));
        if(client_count>5)box(235,51+231*client_sel/client_count,3,6,WHITE,255);
        if(client_mode=='M')ok=tr("Выбор");
        if(client_mode=='D' && client_count && strncmp(client_rows[client_sel],"Стр. ",8))ok=tr("Читать");
        if(client_mode=='H'||client_mode=='R'||client_mode=='T')ok=tr("Читать");
    }
    soft("",ok,tr("Назад"));
}
static void client_key(char k){
    if(k=='e'){home();return;}
    if(client_private()&&!physical_key)return;
    if(client_mode=='B'){client_close();back();return;}
    if(k=='X'||((!client_mode||client_mode=='Q'||client_mode=='V'||strchr("NCPUGS",client_mode))&&k=='r')){
        client_close();back();return;
    }
    if(!client_mode||client_mode=='Q'||client_mode=='V')return;
    if(client_mode=='W'){
        if(k=='r'){client_close();back();}
        else if(k=='o' && client_id==3)client_request('i',"ready");
        return;
    }
    if(client_mode=='Y'){
        if(k=='r'||k=='o')client_request('b',"");
        return;
    }
    if(client_mode=='J'||client_detail){
        if(client_mode=='J' && (k=='o'||k=='r')){
            if(k=='o')client_request('o',"0");else client_request('b',"");
            return;
        }
        if(k=='r'||k=='o'){client_detail=client_top=0;return;}
        int max=client_lines(0)-10;
        int next=client_top+(k=='D'?1:k=='U'?-1:k=='R'?9:k=='L'?-9:0);
        client_top=next<0||max<0?0:next>max?max:next;return;
    }
    if(k=='r'||(k=='o'&&client_mode=='E')){client_request('b',"");return;}
    if(client_id==0 && physical_key && client_mode!='E' && k=='2'){client_request('f',"");return;}
    if(k=='@'){client_request('r',"");return;}
    if(client_id==0 && client_mode=='T' && physical_key){
        if(k=='4'){browse(16);return;}
        if(k=='3' && client_count){client_download();return;}
        if(k=='1'){edit(9);return;}
    }
    if(k=='1'&&(client_mode=='H'||client_mode=='M')){edit(9);return;}
    if(client_mode=='H'&&client_id==1&&physical_key){
        if(k=='2'){browse(12);return;}
        if(k=='3'&&client_count){client_download();return;}
    }
    if(!client_count)return;
    if(k=='o'){
        if(client_id==0 && client_mode=='T' && !strncmp(client_rows[client_sel],"[Файл] ",11)){
            if(physical_key)client_download();
            return;
        }
        if(client_mode=='H'||client_mode=='R'||(client_mode=='T'&&strncmp(client_rows[client_sel],"Стр. ",8))){
            client_detail=1;return;
        }
        if(client_mode=='D' && strncmp(client_rows[client_sel],"Стр. ",8))client_hit=client_sel;
        char num[12];snprintf(num,sizeof num,"%d",client_sel);client_request('o',num);return;
    }
    if(k=='U'||k=='D')client_sel=(client_sel+client_count+(k=='D'?1:-1))%client_count;
    if(k=='R')client_sel=client_sel+5<client_count?client_sel+5:client_count-1;
    if(k=='L')client_sel=client_sel>=5?client_sel-5:0;
}

static void client_browser_key(char k) {
    if(client_mode=='B'){
        if(k=='r'||k=='X'){chrome_close();back();client_close();back();return;}
        if(k=='0' && page==CHROMIUM && client_manual_code() && physical_key){
            chrome_close();back();client_request('i',"ready");return;
        }
        if((k=='1'&&client_id!=3)||k=='A'||k=='Z'||k=='c')return;
    }
    chrome_key(k);return;
}
