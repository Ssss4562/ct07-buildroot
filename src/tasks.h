#pragma once
// Keep service sockets and exact client screens separate. The foreground is
// the only reader of a suspended client's ordered request/response stream.
struct saved_client {
    int fd, count, selected, top, detail, pending, hit;
    pid_t pid;
    char mode, data[sizeof client_data];
    unsigned offsets[160];
};
static struct saved_client *paused_clients[CLIENT_COUNT];
static int task_rows[24], task_origin,task_panel;
enum { TASK_CLIENT=1000 };
static int task_parked(void){
    for(int i=0;i<CLIENT_COUNT;i++)if(paused_clients[i])return 1;
    return java_paused || cta_fd>=0 || chrome_paused;
}
static int client_suspend(void){
    if(client_fd<0 || client_dir>=0 || !client_mode || paused_clients[client_id])return 0;
    struct saved_client *s=calloc(1,sizeof *s);
    if(!s)return 0;
    s->fd=client_fd;s->pid=client_pid;s->mode=client_mode;s->count=client_count;
    s->selected=client_sel;s->top=client_top;s->detail=client_detail;
    s->pending=client_pending;s->hit=client_hit;
    memcpy(s->data,client_data,sizeof s->data);
    for(int i=0;i<s->count;i++)s->offsets[i]=client_rows[i]-client_data;
    paused_clients[client_id]=s;
    client_fd=-1;client_pid=0;client_close();
    return 1;
}
static int client_resume(int id){
    struct saved_client *s=paused_clients[id];if(!s)return 0;
    client_id=id;client_fd=s->fd;client_pid=s->pid;client_mode=s->mode;
    client_count=s->count;client_sel=s->selected;client_top=s->top;client_detail=s->detail;
    client_pending=s->pending;client_hit=s->hit;
    memcpy(client_data,s->data,sizeof client_data);
    for(int i=0;i<s->count;i++)client_rows[i]=client_data+s->offsets[i];
    explicit_bzero(s,sizeof *s);free(s);paused_clients[id]=NULL;
    go(CLIENTS);
    return 1;
}
static int task_reaped(pid_t pid){
    for(int i=0;i<CLIENT_COUNT;i++){
        struct saved_client *s=paused_clients[i];
        if(!s || s->pid!=pid)continue;
        close(s->fd);explicit_bzero(s,sizeof *s);free(s);paused_clients[i]=NULL;
        home_notice(tr("Приложение закрылось"));return 1;
    }
    return 0;
}
static void task_add(int p,const char *name){
    task_rows[count]=p;labels[count++]=name;
}
static void tasks_items(void){
    task_add(HOME,tr("Рабочий стол"));
    if(music_active())task_add(AUDIO,winamp?"Winamp":tr("Музыка"));
    if(fm_fd>=0)task_add(FM_PANEL,tr("FM-радио"));
    if(java_paused)task_add(JAVA,mre_app?"MRE":"Java ME");
    if(cta_fd>=0)task_add(CT_APP,cta_ready?cta.title:"CT App");
    if(chrome_paused && chrome_fd>=0)task_add(CHROMIUM,"Chromium");
    for(int i=0;i<CLIENT_COUNT;i++)if(paused_clients[i])task_add(TASK_CLIENT+i,tr(client_names[i]));
    if(started || elapsed)task_add(WATCH,tr("Секундомер"));
    if(timer_end)task_add(TIMER_SET,tr("Таймер"));
    if(update_pid||update_restart)task_add(UPDATE_PROGRESS,tr("Обновление ПО"));
    if(strcmp(calc,"0")||op)task_add(CALC,tr("Калькулятор"));
    if(sel>=count)sel=count-1;
}
static int task_supported(void){
    switch(page){
    case CLIENTS:return client_fd>=0 && client_dir<0 && client_mode && !strchr("BNCPUGSQWY",client_mode);
    case JAVA:return jpid>0 && !android_app && have_frame && !java_exit_deadline;
    case CHROMIUM:return chrome_fd>=0 && client_fd<0 && chrome_ready;
    case CT_APP:return cta_fd>=0;
    case AUDIO:return music_active();
    case FM_PANEL:return fm_fd>=0 && !fm_menu;
    case HOME:case QUICK:case MENU:case CALC:case WATCH:case CALENDAR:case APPS:case SETTINGS:
    case MEDIA:case GALLERY:case ORG:case MSG:case BOOK:case APP_LIBRARY:case TASKS:return 1;
    default:return 0;
    }
}
static void task_open(void){
    if(!physical_key||phone_state||alerting||sleeping||!task_supported())return;
    panel_owner=-1;
    if(page==TASKS){home();return;}
    if(page==CLIENTS && !client_suspend()){info(tr("Не удалось свернуть"));return;}
    if(page==JAVA){
        if(kill(jpid,SIGSTOP))return;
        js_interrupt();java_paused=1;
        memcpy(paused_frame,rgb,sizeof rgb);
    }
    if(page==CHROMIUM){chrome_paused=1;chrome_click_due=0;}
    sel=depth=0;page=HOME;go(TASKS);items();
}
static void task_select(void){
    if(!physical_key || page!=TASKS)return;
    items();int p=task_rows[sel];back();
    if(p==HOME)return;
    if(p>=TASK_CLIENT){client_resume(p-TASK_CLIENT);return;}
    if(p==JAVA){
        if(!java_paused||jpid<=0)return;
        memcpy(rgb,paused_frame,sizeof rgb);java_paused=0;kill(jpid,SIGCONT);
    }
    if(p==CHROMIUM)chrome_paused=0;
    go(p);
}
static int task_can_close(void){
    return page==TASKS && sel>0 && sel<count && task_rows[sel]!=UPDATE_PROGRESS;
}
static void task_drop(int row){
    if(!physical_key||page!=TASKS)return;
    items();if(row<=0||row>=count)return;
    int p=task_rows[row];
    if(p>=TASK_CLIENT){
        int id=p-TASK_CLIENT;
        struct saved_client *s=paused_clients[id];
        if(s->pid>0)kill(s->pid,SIGKILL);
        close(s->fd);explicit_bzero(s,sizeof *s);free(s);paused_clients[id]=NULL;
    }else if(p==JAVA){
        task_select();press('e');return;
    }else if(p==CT_APP)cta_close();
    else if(p==CHROMIUM)chrome_close();
    else if(p==FM_PANEL)fm_stop();
    else if(p==AUDIO)stop_song();
    else if(p==WATCH)started=elapsed=0;
    else if(p==TIMER_SET)timer_end=0;
    else if(p==CALC){copy_text(calc, sizeof calc, "0");op=0;acc=0;fresh=1;}
    items();
}
static int task_valid(void){
    return page==task_origin&&panel_owner==task_panel && !sleeping&&!phone_state&&!alerting&&task_supported();
}
static int task_timeout(void){
    if(!task_due||tick<task_due)return 0;
    task_due=0;
    if(!task_valid())return 0;
    int old=physical_key;physical_key=1;task_open();physical_key=old;
    return 1;
}
// Green key retains its original action on a short press. Calls and number
// entry never pass through this delay.
static int task_event(char k,int value){
    if(k=='g'&&value==1&&task_supported()&&!sleeping&&!alerting&&!phone_state&&panel_owner<0){
        task_origin=page;task_panel=panel_owner;task_due=tick+650;last_input=tick;return 1;
    }
    if(!task_due)return 0;
    if(value==1&&k!='g'){task_due=0;return 0;}
    if(k!='g'||value)return 0;
    if(task_timeout())return 1;
    task_due=0;
    if(task_valid()){
        int old=physical_key;physical_key=1;press('g');physical_key=old;
    }
    return 0;
}

static void task_list(void) {
    title = tr("Открытые");
    tasks_items();
}
