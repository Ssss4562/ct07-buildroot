#pragma once
static int client_index;
static int client_share_fd(int fd, char op, const char *name) {
    if(fd<0||client_fd<0||!name||strlen(name)>255||strpbrk(name,"\r\n/"))return 0;
    char command[257]={op};
    strcpy(command+1,name);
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
static void client_confirm_screen(void){
    header("Отправить файл?",0);
    selection(4,55,232,230,0);
    compact_title(12,86,212,1,INK,client_data+1);
    wrap(files[client_index],122,0,212,193,INK);
    char size[64];
    snprintf(size,sizeof size,"%lld КБ",(long long)(file_stat[client_index].st_size+1023)/1024);
    center(120,238,0,INK,size);
    soft("","Отправ.","Назад");
}
static void client_confirm_key(char k){
    if(k=='e'){home();return;}
    if(k=='r'){back();return;}
    if(k!='o'||!physical_key||client_mode!='H'||client_fd<0)return;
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
        info("Файл изменён, пуст\nили больше 16 МБ");return;
    }
    int sent=client_share_fd(fd,'u',files[i]);close(fd);
    if(sent)back();else info("Ошибка выбора файла");
}
static void client_download(void){
    if(access("/run/internal-ready",F_OK)){info("Диск E недоступен");return;}
    int dir=open("/run/internal/Downloads",O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
    if(dir<0){info("Нет E:/Downloads");return;}
    char index[16];
    snprintf(index,sizeof index,"%d",client_sel);
    snprintf(client_part,sizeof client_part,".ct07-%ld-%lld.part",(long)getpid(),(long long)tick);
    int fd=openat(dir,client_part,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    if(fd<0){close(dir);info("Не удалось создать файл");return;}
    client_dir=dir;
    if(!client_share_fd(fd,'d',index)){client_cleanup();info("Сбой загрузки");}
    close(fd);
}
static int client_save_as(const char *name,char *result,size_t size){
    if(!visible_name(name)||strpbrk(name,"/\\\r\n")||strlen(name)>190)return 0;
    for(int i=0;i<1000;i++){
        char file[216];
        if(i)snprintf(file,sizeof file,"%d-%.190s",i,name);
        else strcpy(file,name);
        if(!linkat(client_dir,client_part,client_dir,file,0)){
            snprintf(result,size,"Сохранено в E:/Downloads\n%s",file);
            return 1;
        }
        if(errno!=EEXIST)break;
    }
    return 0;
}
