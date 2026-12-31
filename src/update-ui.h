#pragma once
static void update_read(void){
    FILE *f=fopen("/run/symlinux-status","r");
    if(!f)return;
    char b[sizeof update_status];
    if(fgets(b,sizeof b,f)){
        b[strcspn(b,"\r\n")]=0;
        if(*b)snprintf(update_status,sizeof update_status,"%s",b+(*b=='!'));
    }
    fclose(f);
}
static void update_start(void){
    if(!real||!physical_key||!DEVICE_OTA){info("Обновление доступно на CT07");return;}
    if(update_pid){go(UPDATE_PROGRESS);return;}
    if(access("/usr/bin/ct07-update",X_OK)){info("Нет установщика OTA");return;}
    if(update_op && (rat_pid||task_parked()||audio_pid||fm_pid||cam_pid||jpid||usb_worker||gps_pid||vpn_pid||
                     wall_pid||worker||phone_state||call_pending)){
        info("Закройте приложения и остановите воспроизведение");return;
    }
    if(update_op && charge<25 && (!charging||charge<5)){info("Подключите зарядку");return;}
    unlink("/run/symlinux-status");
    copy_text(update_status, sizeof update_status, "Подготовка…");
    pid_t p=fork();
    if(!p){
        for(int i=3;i<4096;i++)close(i);
        execl("/usr/bin/ct07-update","ct07-update",update_ops[update_op],(char*)0);
        _exit(127);
    }
    if(p<0){info("Ошибка запуска OTA");return;}
    update_pid=p;
    go(UPDATE_PROGRESS);
}
static void update_finished(int status){
    update_pid=0;
    update_read();
    if(status && access("/run/symlinux-status",F_OK))copy_text(update_status, sizeof update_status, "Ошибка обновления");
    if(!status){
        FILE *f=fopen("/run/symlinux-status","r");
        if(f){update_restart=fgetc(f)=='!';fclose(f);}
    }
    if(page!=UPDATE_PROGRESS)home_notice(update_status);
}
static void system_select(void){
    if(page==TRANSFER){
        if(!physical_key)return;
        if(!sel&&!nc){info("Нет контактов");return;}
        go(TRANSFER_CONFIRM);return;
    }
    if(page==TASKS){task_select();return;}
    if(update_pid||update_restart){go(UPDATE_PROGRESS);return;}
    update_op=sel;
    if(!sel)update_start();else go(UPDATE_CONFIRM);
}
static void system_key(char k){
    if(page==ABOUT){
        if(strchr("LRUD",k))about_tab^=1;
        else if(k=='r'||k=='o')back();
        else if(k=='e')home();
        return;
    }
    if(k=='e'){home();return;}
    if(k=='r'){back();return;}
    if(k!='o')return;
    if(page==UPDATE_PROGRESS){
        if(update_restart)home();else back();
    }else if(physical_key){
        int was=page;back();
        if(was==TRANSFER_CONFIRM)contacts_transfer(sel);
        else update_start();
    }
}

static void transfer_screen(void) {
    header("Перенос контактов",0);
    selection(4,79,232,167,0);
    wrap(depth && stack[depth-1][1]?"Добавить контакты из E:/Documents/Contacts.vcf? Повторы будут пропущены.":"Сохранить имена и номера в E:/Documents/Contacts.vcf?",114,1,206,223,INK);
    soft("","Да","Назад");
}

static void update_view(void) {
    update_screen(page == UPDATE_CONFIRM);
}
static void update_items(void) {
    title = "Обновление ПО";
    for (size_t i = 0; i < sizeof update_names / sizeof *update_names; i++)
        labels[count++] = update_names[i];
}
static void transfer_items(void) {
    title = "Контакты · VCF";
    labels[count++] = "Экспорт в файл";
    labels[count++] = "Импорт из файла";
}
