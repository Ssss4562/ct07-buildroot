#pragma once
static void cta_tone(int,int);
static int cta_spawn(int fd,int game,int saves) {
    int pair[2];
    if (socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,pair)) return 0;
    const char *program=cta_program(game);
    if (!program) { close(pair[0]); close(pair[1]); return 0; }
    pid_t p=fork();
    if (!p) {
        if (prctl(PR_SET_PDEATHSIG,SIGKILL) || getppid()==1 ||
            (game && fchdir(saves)) || dup2(pair[1],0)<0 || dup2(fd,3)<0 || fcntl(3,F_SETFD,0)) _exit(126);
        close(1);
        close(2);
        for (int i=4;i<4096;i++) close(i);
        if (game) {
            execl(program,"ct07-doom",game==1?"doom.wad":"doom2.wad",
                  (cta_caps&CTA_SOUND)?"sfx":NULL,(char *)0);
        } else {
            char arg[16];
            snprintf(arg,sizeof arg,"%d",cta_caps);
            execl(program,"ct07-app",cta_caps?arg:NULL,(char *)0);
        }
        _exit(127);
    }
    close(pair[1]);
    if (p<0) { cta_worker_clean(); close(pair[0]); return 0; }
    cta_pid=p;
    cta_fd=pair[0];
    cta_game=game;
    return 1;
}
static void cta_open(int fd) {
    if (cta_fd>=0 || cta_pending>=0 ||
        (mkdir("/run/ct07-app-empty",0700) && errno!=EEXIST)) {
        info(tr("CT Apps недоступны"));
        return;
    }
    char header[192]={0};
    if (pread(fd,header,sizeof header-1,0)>=8 && !memcmp(header,"CTAPP/2 ",8)) {
        int mask=cta_permissions(header);
        size_t n=strcspn(header+8,"\r\n");
        if (mask<=0 || !n || n>=sizeof cta.title || (cta_pending=fcntl(fd,F_DUPFD_CLOEXEC,4))<0) {
            info(tr("Ошибка CT App\nПроверьте файл"));
            return;
        }
        cta_caps=mask;
        memcpy(cta.title,header+8,n);
        cta.title[n]=0;
    } else if (!cta_spawn(fd,0,-1)) {
        info(tr("Ошибка запуска"));
        return;
    }
    go(CT_APP);
}
static int cta_wad(int game) {
    const char *roots[]={"/run/internal/Downloads","/run/card","/run/phone/Downloads"};
    for (unsigned i=0;i<sizeof roots/sizeof *roots;i++) {
        int dir=open(roots[i],O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
        if (dir<0) continue;
        int fd=openat(dir,game==1?"doom.wad":"doom2.wad",O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
        if (fd<0) fd=openat(dir,game==1?"DOOM.WAD":"DOOM2.WAD",O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
        close(dir);
        if (fd<0) continue;
        struct stat st;
        uint32_t h[3];
        if (!fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_size<=(128<<20) &&
            pread(fd,h,sizeof h,0)==sizeof h && !memcmp(h,"IWAD",4) &&
            h[1] && h[1]<=65536 && h[2]>=12 && h[2]+16LL*h[1]<=st.st_size) return fd;
        close(fd);
    }
    return -1;
}
static void cta_start_game(int game) {
    int fd=cta_wad(game), sound=cta_caps&CTA_SOUND;
    cta_close();
    if (fd<0) {
        back();
        info(game==1?tr("Нужен файл IWAD\nE:/Downloads/doom.wad"):tr("Нужен файл IWAD\nE:/Downloads/doom2.wad"));
        return;
    }
    const char *path=game==1?"/ct07-system/ct07-doom1":"/ct07-system/ct07-doom2";
    int dir=-1;
    if (!mkdir(path,0700) || errno==EEXIST)
        dir=open(path,O_DIRECTORY|O_NOFOLLOW|O_RDONLY|O_CLOEXEC);
    cta_caps=sound;
    if (dir<0 || fchown(dir,11016,11016) || fchmod(dir,0700) ||
        !cta_spawn(fd,game,dir)) {
        cta_close();
        back();
        info(tr("Ошибка запуска"));
    }
    if (dir>=0) close(dir);
    close(fd);
}
static int cta_receive(void) {
    // Packets on this socket are ordered. Never draw sound data as pixels.
    if (cta_game && recv(cta_fd,NULL,0,MSG_DONTWAIT|MSG_PEEK|MSG_TRUNC)==sizeof(struct doom_pcm)) {
        struct doom_pcm packet;
        if (recv(cta_fd,&packet,sizeof packet,MSG_DONTWAIT|MSG_TRUNC)==sizeof packet)
            cta_pcm_send(&packet);
        return 0;
    }
    struct cta_v2 next;
    size_t size=cta_game?sizeof cta_pixels:cta_caps?sizeof next:sizeof cta;
    ssize_t n=recv(cta_fd,cta_game?(void*)cta_pixels:(void*)&next,size,MSG_DONTWAIT|MSG_TRUNC);
    if (n<0 && (errno==EAGAIN || errno==EINTR)) return 0;
    if (n!=(ssize_t)size || (!cta_game && next.basic.count>CTA_MAX)) {
        int game=cta_game, shown=cta_ready;
        cta_close();
        if (page == CT_APP) {
            back();
            if (!game) info(tr("Ошибка CT App\nПроверьте файл"));
            else if (!shown) info(tr("Ошибка запуска IWAD"));
        }
        return 1;
    }
    cta_worker_clean();
    cta_ready=1;
    if (cta_game) return 1;
    cta=next.basic;
    cta.title[sizeof cta.title-1]=cta.left[sizeof cta.left-1]=cta.ok[sizeof cta.ok-1]=0;
    if (!cta_caps || page!=CT_APP || sleeping || phone_state || alerting) return 1;
    if ((cta_caps&CTA_SOUND) && next.hz>=100 && next.hz<=3000 && next.ms>=20 && next.ms<=400)
        cta_tone(next.hz,next.ms);
    if ((cta_caps&CTA_DOOM) && (next.game==1 || next.game==2)) cta_start_game(next.game);
    else if ((cta_caps&CTA_CMD) && next.terminal) {
        cta_close();
        back();
        go(SHELL_CONFIRM);
    }
    return 1;
}
static void cta_game_key(char k,int release) {
    if (k=='0') {
        if (!release) cta_wide=!cta_wide;
        return;
    }
    if (!k || !strchr("UDLRolg123456789*#",k)) return;
    unsigned char b=k | (release?128:0);
    send(cta_fd,&b,1,MSG_NOSIGNAL|MSG_DONTWAIT);
}
static void cta_key(char k) {
    if (k=='e') home();
    else if (k=='r') { cta_close(); back(); }
    else if (cta_pending>=0) {
        if (k!='o' || !physical_key || !real) return;
        int fd=cta_pending;
        cta_pending=-1;
        if (!cta_spawn(fd,0,-1)) { cta_close(); back(); info(tr("Ошибка запуска")); }
        close(fd);
    } else if (cta_game) {
        cta_game_key(k,0);
        if (!physical_key) cta_game_key(k,1);
    } else if (cta_fd>=0 && strchr("UDLRolg0123456789*#",k))
        send(cta_fd,&k,1,MSG_NOSIGNAL|MSG_DONTWAIT);
}
