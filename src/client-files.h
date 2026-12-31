#pragma once
static int client_index;
static int client_share_fd(int fd, char op, const char *name) {
    if(fd<0||client_fd<0||!name)return 0;
    if(op=='a' ? strlen(name)>=sizeof entry : strlen(name)>255||strpbrk(name,"\r\n/"))return 0;
    char command[1+sizeof entry]={op};
    if (!copy_text(command + 1, sizeof command - 1, name)) return 0;
    struct iovec vec={command,strlen(command)};
    union {struct cmsghdr align;char buf[CMSG_SPACE(sizeof(int))];} control={0};
    struct msghdr msg={.msg_iov=&vec,.msg_iovlen=1,.msg_control=control.buf,.msg_controllen=sizeof control.buf};
    struct cmsghdr *c=CMSG_FIRSTHDR(&msg);
    c->cmsg_level=SOL_SOCKET;c->cmsg_type=SCM_RIGHTS;c->cmsg_len=CMSG_LEN(sizeof(int));
    memcpy(CMSG_DATA(c),&fd,sizeof fd);
    if(sendmsg(client_fd,&msg,MSG_NOSIGNAL|MSG_DONTWAIT)!=(ssize_t)vec.iov_len)return 0;
    client_mode=0;
    return 1;
}
static int reply_unchanged(int fd,const struct stat *old){
    struct stat st;
    return fd>=0 && !fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_nlink &&
        st.st_dev==old->st_dev && st.st_ino==old->st_ino && st.st_size==old->st_size &&
        st.st_ctim.tv_sec==old->st_ctim.tv_sec && st.st_ctim.tv_nsec==old->st_ctim.tv_nsec;
}
static void reply_pick(void){
    int dir=deletion_dir("/run"),fd=-1;
    if(dir>=0){
        if(unchanged_file(dir,sel))
            fd=openat(dir,files[sel],O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
        close(dir);
    }
    struct stat chosen=file_stat[sel];
    if(!reply_unchanged(fd,&chosen) || chosen.st_size<1 || chosen.st_size>(16<<20)){
        if(fd>=0)close(fd);
        info(tr("Файл недоступен\nили больше 16 МБ"));
        return;
    }
    open_picture(fd);
    if(page!=IMAGE){close(fd);return;}
    back();
    reply_detach();
    reply_fd=fd;
    reply_stat=chosen;
    for(int y=0;y<160;y++)for(int x=0;x<120;x++)
        memcpy(reply_thumb[y][x],rgb+(2*y*W+2*x)*3,3);
    back();
}
static void client_confirm_screen(void){
    if(client_id==0 && (kind==16 || reply_fd>=0)){
        header(tr("Выложить на 4PDA?"),0);
        selection(4,52,232,235,0);
        compact_title(10,74,215,1,INK,client_data+1);
        for(int y=0;y<160;y++)for(int x=0;x<120;x++){
            const unsigned char *p=reply_fd>=0?reply_thumb[y][x]:rgb+(2*y*W+2*x)*3;
            fb[81+y][60+x]=(p[0]<<16)|(p[1]<<8)|p[2];
        }
        compact_title(10,258,215,0,INK,reply_fd>=0?(*entry?entry:tr("Без текста")):files[client_index]);
        center(120,279,0,INK,tr("Публично под спойлером"));
        soft("",tr("Отправ."),reply_fd>=0?tr("Назад"):tr("Отмена"));
        return;
    }
    header(tr("Отправить файл?"),0);
    selection(4,55,232,230,0);
    compact_title(12,86,212,1,INK,client_data+1);
    wrap(files[client_index],122,0,212,193,INK);
    char size[64];
    snprintf(size,sizeof size,tr("%lld КБ"),(long long)(file_stat[client_index].st_size+1023)/1024);
    center(120,238,0,INK,size);
    soft("",tr("Отправ."),tr("Назад"));
}
static void client_confirm_key(char k){
    if(k=='e'){home();return;}
    if(k=='r'){back();return;}
    if(reply_fd>=0){
        if(k!='o'||!physical_key||!real||client_fd<0||client_id!=0||client_mode!='T'||
           !depth||stack[depth-1][0]!=EDITOR||editing!=9)return;
        back();
        if(!reply_unchanged(reply_fd,&reply_stat)||lseek(reply_fd,0,SEEK_SET)<0){
            info(tr("Файл изменён. Выберите фото заново"));
            return;
        }
        if(!client_share_fd(reply_fd,'a',entry)){info(tr("Ошибка отправки"));return;}
        reply_sending=1;
        back();
        return;
    }
    int forum=client_id==0 && kind==16 && client_mode=='T';
    if(k!='o'||!physical_key||client_fd<0||(!forum && (client_id!=1 || client_mode!='H')))return;
    int i=client_index,dir=deletion_dir("/run"),fd=-1;
    if(dir>=0){
        if(i>=0&&i<nf&&unchanged_file(dir,i))
            fd=openat(dir,files[i],O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
        close(dir);
    }
    back();
    struct stat st;
    if(fd<0||fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_ino!=file_stat[i].st_ino||
       st.st_dev!=file_stat[i].st_dev||st.st_size<1||st.st_size>16*1024*1024){
        if(fd>=0)close(fd);
        info(tr("Файл изменён, пуст\nили больше 16 МБ"));return;
    }
    int sent=client_share_fd(fd,forum?'p':'u',files[i]);close(fd);
    if(sent)back();else info(tr("Ошибка выбора файла"));
}
static void client_download(void){
    if(access("/run/internal-ready",F_OK)){info(tr("Диск E недоступен"));return;}
    int dir=open("/run/internal/Downloads",O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
    if(dir<0){info(tr("Нет E:/Downloads"));return;}
    char index[16];
    snprintf(index,sizeof index,"%d",client_sel);
    snprintf(client_part,sizeof client_part,".ct07-%ld-%lld.part",(long)getpid(),(long long)tick);
    int fd=openat(dir,client_part,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    if(fd<0){close(dir);info(tr("Не удалось создать файл"));return;}
    client_dir=dir;
    if(!client_share_fd(fd,'d',index)){client_cleanup();info(tr("Сбой загрузки"));}
    close(fd);
}
static int client_save_as(const char *name,char *result,size_t size){
    if(!visible_name(name)||strpbrk(name,"/\\\r\n")||strlen(name)>190)return 0;
    for(int i=0;i<1000;i++){
        char file[216];
        if(i)snprintf(file,sizeof file,"%d-%.190s",i,name);
        else if (!copy_text(file, sizeof file, name)) return 0;
        if(!linkat(client_dir,client_part,client_dir,file,0)){
            snprintf(result,size,tr("Сохранено в E:/Downloads\n%s"),file);
            return 1;
        }
        if(errno!=EEXIST)break;
    }
    return 0;
}
