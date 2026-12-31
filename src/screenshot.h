#pragma once
// A single RGB PNG. Stored DEFLATE blocks keep the encoder small and bounded
// on builds without libpng or zlib. Pixels are captured before RGB565 conversion.
static void png32(unsigned char *p,uint32_t v){
    p[0]=v>>24;p[1]=v>>16;p[2]=v>>8;p[3]=v;
}
static void png_chunk(FILE *f,const char type[4],const unsigned char *data,unsigned n){
    unsigned char word[4];
    uint32_t crc=~0u,tab[256];
    for(unsigned i=0;i<256;i++){
        uint32_t c=i;
        for(int k=0;k<8;k++)c=(c>>1)^((c&1)?0xedb88320u:0);
        tab[i]=c;
    }
    png32(word,n);fwrite(word,1,4,f);fwrite(type,1,4,f);
    if(n)fwrite(data,1,n,f);
    for(unsigned i=0;i<n+4;i++)
        crc=(crc>>8)^tab[(crc^(i<4?(unsigned char)type[i]:data[i-4]))&255];
    png32(word,~crc);fwrite(word,1,4,f);
}
static int shot_png(FILE *f){
    unsigned char header[13]={0},block[65535+5];
    png32(header,W);png32(header+4,H);header[8]=8;header[9]=2;
    fwrite("\211PNG\r\n\032\n",1,8,f);
    png_chunk(f,"IHDR",header,13);
    png_chunk(f,"IDAT",(const unsigned char *)"\x78\x01",2);
    uint32_t a=1,b=0;
    for(int y=0;y<H;){
        unsigned n=0;
        while(y<H && n+1+3*W<=65535){
            block[5+n++]=0;
            for(int x=0;x<W;x++){
                unsigned c=fb[y][x];
                block[5+n++]=c>>16;block[5+n++]=c>>8;block[5+n++]=c;
            }
            y++;
        }
        for(unsigned i=0;i<n;i++){a=(a+block[5+i])%65521;b=(b+a)%65521;}
        block[0]=y==H;block[1]=n;block[2]=n>>8;block[3]=~block[1];block[4]=~block[2];
        png_chunk(f,"IDAT",block,n+5);
    }
    png32(block,(b<<16)|a);png_chunk(f,"IDAT",block,4);
    png_chunk(f,"IEND",NULL,0);
    return !ferror(f) && !fflush(f);
}
static const char *shot_path(void){
    return access("/run/internal-ready",F_OK)?"/run/phone/Pictures/Screenshots":"/run/internal/Pictures/Screenshots";
}
static int shot_dir(void){
    const char *root=access("/run/internal-ready",F_OK)?"/run/phone":"/run/internal";
    int dir=open(root,O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC|O_RDONLY);
    const char *dirs[]={"Pictures","Screenshots"};
    for(int i=0;i<2 && dir>=0;i++){
        mkdirat(dir,dirs[i],0700);
        int sub=openat(dir,dirs[i],O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC|O_RDONLY);
        close(dir);
        dir=sub;
    }
    return dir;
}
static int shot_save(int dir,time_t now){
    char stamp[40],name[72],tmp[48];
    struct tm tm;
    if(dir<0||!localtime_r(&now,&tm)||!strftime(stamp,sizeof stamp,"CT_%Y%m%d_%H%M%S",&tm))return 0;
    snprintf(tmp,sizeof tmp,".capture-%ld.part",(long)getpid());
    int fd=openat(dir,tmp,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    if(fd<0)return 0;
    FILE *f=fdopen(fd,"wb");
    int ok=f && shot_png(f) && !fsync(fd);
    if(f){if(fclose(f))ok=0;}else close(fd);
    int saved=0;
    for(int i=0;ok && i<1000;i++){
        snprintf(name,sizeof name,"%s_%03d.png",stamp,i);
        if(!linkat(dir,tmp,dir,name,0)){saved=1;break;}
        if(errno!=EEXIST)break;
    }
    unlinkat(dir,tmp,0);
    if(saved)fsync(dir);
    return saved;
}
static int shot_safe(void){
    if(booting || sleeping || page==LOCK || phone_state || alerting || qr_mode() || page==SHELL ||
       page==SHELL_CONFIRM || page==DEVICE_ID || page==HAPP || page==VPN_SERVERS ||
       page==ADB_TRUST || page==ADB_FORGET || page==BT_PAIR ||
       (page==EDITOR && (editor_secret() || editing==10))) return 0;
    return !client_private() || (client_mode && strchr("LRTDJHM",client_mode));
}
static int shot_pending;
static pid_t shot_pid;
static const char *shot_note;
static int64_t shot_until;
static void shot_notice(const char *s){
    shot_note=s;
    shot_until=tick+1350;
}
static void shot_request(void){
    if(!real || sleeping || shot_pid>0)return;
    if(!shot_safe()){shot_notice(tr("Снимок недоступен"));return;}
    shot_pending=1;
    last_input=tick;
}
static void shot_frame(void){
    if(shot_pending){
        shot_pending=0;
        if(shot_safe()){
            shot_pid=fork();
            if(!shot_pid){
                alarm(8);
                for(int i=3;i<4096;i++)close(i);
                int dir=shot_dir();
                _exit(shot_save(dir,time(NULL))?0:1);
            }
            if(shot_pid<0){shot_pid=0;shot_notice(tr("Ошибка снимка"));}
        }
    }
    if(shot_note && tick<shot_until && !sleeping){
        box(6,253,228,30,0x04213d,236);
        center(120,274,1,WHITE,shot_note);
    }
}
