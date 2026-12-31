#pragma once
static int app_file(const char *file) {
    return ends(file,".ctapp") || ends(file,".jar");
}
static const char *app_dir(const char *file) {
    return ends(file,".jar") ? "/run/phone/Java" : "/run/phone/Apps";
}
// Never replace an existing application or expose a partial file.
static int copy_app(int fd,const char *file,const char *dir) {
    struct stat st;
    if (!visible_name(file) || !app_file(file) || fstat(fd,&st) || !S_ISREG(st.st_mode) ||
        st.st_size<1 || st.st_size>(ends(file,".jar") ? 16<<20 : CTA_SIZE)) return 0;
    char magic[4];
    if(ends(file,".jar") && (pread(fd,magic,4,0)!=4 || memcmp(magic,"PK\003\004",4))) return 0;
    int dest=open(dir,O_DIRECTORY|O_NOFOLLOW|O_RDONLY|O_CLOEXEC);
    if(dest<0)return 0;
    const char *tmp=".install.tmp";
    unlinkat(dest,tmp,0);
    int out=openat(dest,tmp,O_EXCL|O_CREAT|O_WRONLY|O_CLOEXEC,0600);
    int rc=0;
    if(out>=0){
        char buf[16384];
        off_t off=0;
        while(off<st.st_size){
            ssize_t n=pread(fd,buf,sizeof buf,off);
            if(n<=0 || write(out,buf,n)!=n)break;
            off+=n;
        }
        int ok=off==st.st_size && !fsync(out);
        if(close(out)==0 && ok){
            if(!linkat(dest,tmp,dest,file,0))rc=1;
            else if(errno==EEXIST)rc=-1;
        }
        unlinkat(dest,tmp,0);
        fsync(dest);
    }
    close(dest);
    return rc;
}
static void install_selected(void) {
    if(!physical_key || !real || !nf || folder[sel] || !app_file(files[sel]))return;
    int dir=deletion_dir("/run"),fd=-1;
    if(dir>=0){
        if(unchanged_file(dir,sel))fd=openat(dir,files[sel],O_RDONLY|O_NONBLOCK|O_NOFOLLOW|O_CLOEXEC);
        close(dir);
    }
    int result=0;
    if(fd>=0){
        result=copy_app(fd,files[sel],app_dir(files[sel]));
        close(fd);
    }
    info(result>0 ? (ends(files[sel],".jar")?tr("Установлено\nCT Apps → Java ME"):tr("Установлено\nCT Apps → Файлы CT Apps"))
                  : result<0 ? tr("Уже установлено\nФайл не заменён") : tr("Не удалось установить\nПроверьте файл и память"));
}
