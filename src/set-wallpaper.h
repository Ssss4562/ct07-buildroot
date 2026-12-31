#pragma once
static void wall_set(int i,int target) {
    if(!physical_key || !real || wall_pid || i<0 || i>=nf || folder[i])return;
    int dir=deletion_dir("/run"),fd=-1;
    if(dir>=0){
        if(unchanged_file(dir,i))fd=openat(dir,files[i],O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
        close(dir);
    }
    if(fd<0){info(tr("Файл недоступен"));return;}
    wall_target=target;
    unlink(paper_tmp[wall_target]);
    int out=open(paper_tmp[wall_target],O_CREAT|O_EXCL|O_CLOEXEC|O_WRONLY,0600);
    if(out<0){close(fd);info(tr("Недостаточно места"));return;}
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
        wall_pid=0;unlink(paper_tmp[wall_target]);info(tr("Мало памяти"));return;
    }
    go(WALL_WAIT);
}
static void wall_cancel(void) {
    if(wall_pid>0)kill(wall_pid,SIGKILL);
    wall_pid=0;
    unlink(paper_tmp[wall_target]);
}
static void wall_done(int status) {
    wall_pid=0;
    if(page!=WALL_WAIT){unlink(paper_tmp[wall_target]);return;}
    back();
    int fd=open(paper_tmp[wall_target],O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    int ok=!status && wall_length(fd) && !fsync(fd);
    if(fd>=0)close(fd);
    if(!ok || rename(paper_tmp[wall_target],paper_path[wall_target])){
        unlink(paper_tmp[wall_target]);
        info(WIFEXITED(status)&&WEXITSTATUS(status)==2 ? tr("GIF длиннее 180 кадров") : tr("Не удалось загрузить\nПроверьте файл и память"));
        return;
    }
    if(wall_target!=DESKTOP_PAPER){
        custom_frame_reset();
        saver_style[wall_target]=CUSTOM;
        save();
        info(wall_target==BOOT_PAPER ? tr("Заставка включения\nустановлена") : tr("Заставка сна\nустановлена"));
        return;
    }
    background=4;
    wallpaper();
    save();
    info(wall_count>1?tr("GIF на рабочем столе"):tr("Обои установлены"));
}
static int wall_active(void) {
    return (page==HOME || page==LOCK) && wall_count>1 && !sleeping && !dim && !booting && !alerting && !phone_state;
}
static int gif_active(void){
    return page==IMAGE && gif_socket>=0 && !sleeping && !dim && !booting && !alerting && !phone_state;
}
static int wall_timeout(void) {
    if(gif_active() && gif_used==sizeof gif_next && gif_due<=tick+220)
        return gif_due>tick ? (int)(gif_due-tick) : 0;
    if(!wall_active() || wall_due>tick+220)return 220;
    return wall_due>tick?(int)(wall_due-tick):0;
}

static void wall_wait_screen(void) {
    header(tr(paper_label[wall_target]), 0);
    center(120, 155, 1, WHITE, tr("Подготовка…"));
    soft("", "", tr("Отмена"));
}
static void wall_wait_key(char k) {
    if (k != 'r' && k != 'e') return;
    wall_cancel();
    if (k == 'e') home();
    else back();
}

static void style_select(void){
    int target=style_target();
    if(sel==CUSTOM){pick_paper(target);return;}
    saver_style[target]=sel;
    save();
    back();
}
static void style_preview(void){
    preview_target=style_target();
    preview_style=sel;
    custom_frame_reset();
    if(sel==CUSTOM && !custom_frame(preview_target,0)){
        info(tr("Сначала выберите\nфото или GIF"));
        return;
    }
    preview_start=tick;
    go(STYLE_PREVIEW);
}
static void preview_key(char k){
    if(k=='e'){home();return;}
    if(k!='r' && k!='o')return;
    back();
    if(k=='o'){
        saver_style[preview_target]=preview_style;
        save();
        back();
    }
}
