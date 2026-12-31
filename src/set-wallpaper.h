#pragma once
static void wall_set(int i) {
    if(!physical_key || !real || wall_pid || i<0 || i>=nf || folder[i])return;
    int dir=deletion_dir("/run"),fd=-1;
    if(dir>=0){
        if(unchanged_file(dir,i))fd=openat(dir,files[i],O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
        close(dir);
    }
    if(fd<0){info("Файл недоступен");return;}
    unlink(WALL_PATH ".new");
    int out=open(WALL_PATH ".new",O_CREAT|O_EXCL|O_CLOEXEC|O_WRONLY,0600);
    if(out<0){close(fd);info("Нет места для обоев");return;}
    wall_pid=fork();
    if(!wall_pid){
        if(dup2(fd,0)<0 || dup2(out,1)<0)_exit(1);
        for(int n=3;n<4096;n++)close(n);
        execl("/usr/bin/picture","picture","--wallpaper",(char *)0);
        _exit(1);
    }
    close(out);
    close(fd);
    if(wall_pid<0){
        wall_pid=0;unlink(WALL_PATH ".new");info("Мало памяти");return;
    }
    go(WALL_WAIT);
}
static void wall_cancel(void) {
    if(wall_pid>0)kill(wall_pid,SIGKILL);
    wall_pid=0;
    unlink(WALL_PATH ".new");
}
static void wall_done(int status) {
    wall_pid=0;
    if(page!=WALL_WAIT){unlink(WALL_PATH ".new");return;}
    back();
    int fd=open(WALL_PATH ".new",O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    int ok=!status && wall_length(fd) && !fsync(fd);
    if(fd>=0)close(fd);
    if(!ok || rename(WALL_PATH ".new",WALL_PATH)){
        unlink(WALL_PATH ".new");
        info(WIFEXITED(status)&&WEXITSTATUS(status)==2 ? "GIF длиннее 180 кадров" : "Не удалось загрузить\nПроверьте файл и память");
        return;
    }
    background=4;
    wallpaper();
    save();
    info(wall_count>1?"GIF на рабочем столе":"Обои установлены");
}
static int wall_active(void) {
    return page==HOME && wall_count>1 && !sleeping && !dim && !booting && !alerting && !phone_state;
}
static int wall_timeout(void) {
    if(!wall_active() || wall_due>tick+220)return 220;
    return wall_due>tick?(int)(wall_due-tick):0;
}

static void wall_wait_screen(void) {
    header("Обои", 0);
    center(120, 155, 1, WHITE, "Подготовка обоев…");
    soft("", "", "Отмена");
}
static void wall_wait_key(char k) {
    if (k != 'r' && k != 'e') return;
    wall_cancel();
    if (k == 'e') home();
    else back();
}
