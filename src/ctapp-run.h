#pragma once
static void cta_open(int fd) {
    int pair[2];
    if (cta_fd>=0 || access("/usr/bin/ct07-app", X_OK) ||
        (mkdir("/run/ct07-app-empty",0700) && errno!=EEXIST) ||
        socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,pair)) {
        info(tr("CT Apps недоступны"));
        return;
    }
    pid_t p=fork();
    if (!p) {
        if (prctl(PR_SET_PDEATHSIG,SIGKILL) || getppid()==1 ||
            dup2(pair[1],0)<0 || dup2(fd,3)<0 || fcntl(3,F_SETFD,0)) _exit(126);
        close(1);
        close(2);
        for (int i=4;i<4096;i++) close(i);
        execl("/usr/bin/ct07-app","ct07-app",(char *)0);
        _exit(127);
    }
    close(pair[1]);
    if (p<0) {
        close(pair[0]);
        info(tr("Ошибка запуска"));
        return;
    }
    cta_pid=p;
    cta_fd=pair[0];
    go(CT_APP);
}
static void cta_receive(void) {
    ssize_t n=recv(cta_fd,&cta,sizeof cta,MSG_DONTWAIT|MSG_TRUNC);
    if (n<0 && (errno==EAGAIN || errno==EINTR)) return;
    if (n!=sizeof cta || cta.count>CTA_MAX) {
        cta_close();
        if (page == CT_APP) {
            back();
            info(tr("Ошибка CT App\nПроверьте файл"));
        }
        return;
    }
    cta.title[sizeof cta.title-1]=cta.left[sizeof cta.left-1]=cta.ok[sizeof cta.ok-1]=0;
    cta_ready=1;
}
static void cta_key(char k) {
    if (k=='e') home();
    else if (k=='r') { cta_close(); back(); }
    else if (cta_fd>=0 && strchr("UDLRolg0123456789*#",k))
        send(cta_fd,&k,1,MSG_NOSIGNAL|MSG_DONTWAIT);
}
