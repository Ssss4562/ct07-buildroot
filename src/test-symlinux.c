// Run in an empty directory. No radio, account or network access.
#define SYM_TEST 1
#define WALL_PATH "./.wallpaper.v1"
#define KEYPAD_LED_DIR "."
#define main device_entry
#include "phone.c"
#undef main
#include <assert.h>
static void send_keys(const char *p){
    for(;*p;p++){tick+=90;press(*p);render();}
}
static void hold_green(void){
    assert(task_event('g',1));
    tick+=640;assert(!task_timeout());
    tick+=11;assert(task_timeout());
    assert(page==TASKS);
    task_event('g',0);
    render();
}
static int pair_for(int id,const char *value){
    int fd[2];
    assert(!socketpair(AF_UNIX,SOCK_SEQPACKET,0,fd));
    client_id=id;client_fd=fd[0];go(CLIENTS);
    assert(send(fd[1],value,strlen(value),0)>0);client_update();return fd[1];
}
static void text_test(void) {
    char buf[5] = "old";
    assert(!copy_text(buf, 0, "x") && !strcmp(buf, "old"));
    assert(!copy_text(buf, sizeof buf, "12345") && !strcmp(buf, "old"));
    assert(copy_text(buf, sizeof buf, "1234") && !strcmp(buf, "1234"));
    assert(copy_text(buf, sizeof buf, buf + 1) && !strcmp(buf, "234"));

    FILE *f = tmpfile();
    assert(f);
    fputs("BEGIN:VCARD\r\nFN:Test\r\nNOTE:", f);
    for (int i = 0; i < 506; ++i) fputc('a', f);
    fputs("TEL:000\r\nTEL:tel:+1 (234) 567-89\r\nEND:VCARD\r\n", f);
    fputs("BEGIN:VCARD\nFN:Incomplete\nTEL:12345\n", f);
    rewind(f);
    struct vcard card;
    assert(vcard_next(f, &card) && !strcmp(card.name, "Test"));
    assert(!strcmp(card.number, "+123456789"));
    assert(!vcard_next(f, &card));
    fclose(f);
    puts("Bounded copies, vCard line boundaries and incomplete records OK");
}
static void keypad_verify(int level) {
    assert(readnum("keyboard-backlight/brightness", -1) == level);
    assert(readnum("button-backlight/brightness", -1) == level);
}
static void keypad_test(void) {
    real = 1;
    assert(!mkdir("keyboard-backlight", 0700));
    assert(!mkdir("button-backlight", 0700));
    assert(!close(creat("keyboard-backlight/brightness", 0600)));
    assert(!close(creat("button-backlight/brightness", 0600)));
    keypad_dark();
    keypad_verify(0);
    assert(keypad_seconds[keypad_mode] == 10);
    keypad_event(keycode(KEY_OK), 1, 0);
    keypad_verify(255);
    tick += 9800;
    keypad_event(keycode(KEY_LEFTALT), 1, 0);
    tick += 9999;
    keypad_timeout(0);
    keypad_verify(255);
    keypad_event('o', 0, 0);
    keypad_event(0, 1, 0);
    tick++;
    keypad_timeout(0);
    keypad_verify(0);
    for (int sleep = 1; sleep <= 2; sleep++) {
        keypad_event(keycode(KEY_2), 1, sleep);
        keypad_verify(0);
        keypad_event(keycode(KEY_POWER), 1, sleep);
        keypad_verify(255);
        keypad_timeout(sleep);
        keypad_verify(0);
    }
    send_keys("o476");
    assert(page == KEYPAD_LIGHT && sel == 2 && count == 5);
    send_keys("Dr");
    assert(page == DISPLAY && keypad_mode == 2);
    for (int i = 0; i < KEYPAD_CHOICES; i++) {
        char choice[] = {'6', '1'+i, 0};
        send_keys(choice);
        assert(page == DISPLAY && sel == 5 && keypad_mode == i);
        keypad_mode = -1;
        load();
        assert(keypad_mode == i);
        keypad_event('o', 1, 0);
        keypad_verify(i ? 255 : 0);
        tick += 1000 * keypad_seconds[i];
        keypad_timeout(0);
        keypad_verify(0);
    }
    keypad_load("999");
    assert(keypad_mode == 4);
    send_keys("63e");
    keypad_dark();
    assert(keypad_mode == 2);
    real = 0;
    puts("Keypad LEDs: physical keys, timeout, red wake, sleep, settings and persistence OK");
}
static void checklist_test(void) {
    send_keys("o1#"); assert(page == EDITOR && editing == 0);
    send_keys("eo2#"); assert(page == EDITOR && editing == 2);
    send_keys("eo72#"); assert(page == EDITOR && editing == 1);
    send_keys("eo79"); assert(page == TODO_LIST && !todos.size);
    send_keys("o2o"); assert(todos.size == 1 && !strcmp(todos.rows[0].label,"а"));
    send_keys("#3o"); assert(todos.size == 2 && sel == 1);
    send_keys("l2"); assert(todo_done() == 1 && todos.rows[1].done);
    send_keys("l3"); assert(page == EDITOR && !strcmp(entry,"д"));
    send_keys("2o"); assert(todos.rows[1].done && !strcmp(todos.rows[1].label,"да"));
    send_keys("0r"); assert(todos.size == 2 && sel == 1);
    send_keys("l4r"); assert(todos.size == 2 && sel == 1);
    send_keys("r"); assert(page == ORG && sel == 8);
    real = 1;
    send_keys("9#2o#3oo"); assert(todo_done() == 1);
    send_keys("r"); memset(&todos,0,sizeof todos);
    send_keys("9"); assert(todos.size == 2 && todos.rows[1].done);
    send_keys("D0o"); assert(todos.size == 1 && sel == 0 && !todo_done());
    assert(!strcmp(todos.rows[0].label,"а"));
    assert(!mkdir(TODO_PATH ".new",0700));
    send_keys("o"); assert(page == INFO && !todo_done());
    assert(!rmdir(TODO_PATH ".new"));
    send_keys("rl4o"); assert(page == TODO_LIST && !todos.size);
    send_keys("r9"); assert(!todos.size);
    send_keys("r");
    FILE *bad = fopen(TODO_PATH, "w"); assert(bad);
    fputs("1\tpartial",bad); fclose(bad);
    send_keys("9"); assert(page == INFO && !todos.size);
    assert(!unlink(TODO_PATH));
    send_keys("r9"); assert(page == TODO_LIST);
    real = 0;
    for (int i = 0; i < TODO_LIMIT; i++) send_keys("#2o");
    send_keys("#"); assert(page == INFO && todos.size == TODO_LIMIT);
    send_keys("rR"); assert(sel == TODO_LIMIT-1);
    send_keys("UL"); assert(sel == TODO_LIMIT-7);
    send_keys("o0o"); assert(todos.size == TODO_LIMIT-1 && !todo_done());
    send_keys("e");
    puts("Checklist, shortcuts, persistence, failed write, deletion and capacity OK");
}
static void style_test(void){
    static unsigned old[H][W];
    send_keys("o477");
    assert(page==SLEEP_STYLE && count==STYLE_COUNT);
    for(int i=ORBIT;i<=WAVES;i++){
        send_keys("Dlo");
        assert(page==STYLE_PREVIEW && preview_style==i);
        memcpy(old,fb,sizeof fb);
        tick+=430;render();
        assert(memcmp(old,fb,sizeof fb));
        send_keys("r");
        assert(page==SLEEP_STYLE && saver_style[SLEEP_PAPER]==ORIGINAL);
    }
    send_keys("loo");
    assert(page==DISPLAY && saver_style[SLEEP_PAPER]==WAVES);
    send_keys("82");
    assert(page==DISPLAY && saver_style[BOOT_PAPER]==ORBIT);
    real=1; save();
    saver_style[BOOT_PAPER]=saver_style[SLEEP_PAPER]=0;
    load();real=0;
    assert(saver_style[SLEEP_PAPER]==WAVES && saver_style[BOOT_PAPER]==ORBIT);
    send_keys("76");
    assert(saver_style[SLEEP_PAPER]==DISABLED && page==DISPLAY);
    send_keys("75"); // Simulator has no storage picker.
    assert(page==INFO && pick_target==SLEEP_PAPER);
    send_keys("e");
    saver_style[BOOT_PAPER]=saver_style[SLEEP_PAPER]=0;
    puts("Sleep and startup animations, preview, cancel, apply and reload OK");
}
static void regional_test(void){
    // Use simulated time throughout. Enable persistence only for the scratch file.
    real=0;physical_key=1;
    size_t rows=sizeof ui_strings/sizeof *ui_strings;
    for(size_t i=0;i<rows;i++){
        if(i)assert(strcmp(ui_strings[i-1][0],ui_strings[i][0])<0);
        for(ui_language=0;ui_language<LANG_COUNT;ui_language++){
            const char *s=tr(ui_strings[i][0]);
            assert(*s && !strcmp(s,ui_strings[i][ui_language]));
            for(const char *p=s;*p;){
                unsigned char c=*p;
                const struct glyph *g=glyph(0,&p);
                if(c>=128)assert(g!=&atlas[0]['?'-32]);
            }
        }
    }
    ui_language=0;
    send_keys("o4UUUUUUo2");
    assert(page==SETTINGS && !strcmp(title,"Settings") && !strcmp(labels[14],"Date and time"));
    assert(default_mode(0)==2 && default_mode(1)==3);
    update_message("Доступна 0.5.6 · 8.2 МБ");
    assert(!strcmp(update_status,"Available 0.5.6 · 8.2 MB"));
    update_message("Загрузка 0.5.6 · 75%");
    assert(!strcmp(update_status,"Downloading 0.5.6 · 75%"));
    send_keys("o3");
    assert(page==SETTINGS && !strcmp(title,"Налаштування") && !strcmp(labels[15],"Клавіатура"));
    edit(0);assert(page==EDITOR && mode==5);
    send_keys("2222233344");
    assert(!strcmp(entry,"ґєі"));
    tick+=1500;
    send_keys("444");
    assert(!strcmp(entry,"ґєії"));
    send_keys("#22222");
    assert(!strcmp(entry,"ґєіїҐ"));
    send_keys("eo4UUUUo1321");
    assert(page==KEYBOARD_PREFS && input_language==LANG_EN && tap_speed==0);
    edit(0);send_keys("2");tick+=500;send_keys("2");
    assert(!strcmp(entry,"aa"));
    send_keys("eo4UUUUUo");
    assert(page==DATE_TIME && !manual_clock);
    send_keys("12400o");assert(page==INFO && !manual_clock);
    send_keys("rr");assert(page==DATE_TIME && !manual_clock);
    send_keys("229022027o");assert(page==INFO && !manual_clock);
    send_keys("r29022028o");
    assert(page==DATE_TIME && manual_clock && today.tm_mday==29 && today.tm_mon==1 && today.tm_year==128);
    send_keys("12359o");
    assert(page==DATE_TIME && !strcmp(clocktext,"23:59"));
    send_keys("1UDr");assert(page==DATE_TIME && !strcmp(clocktext,"23:59"));
    real=1;save();ui_language=0;input_language=-1;tap_speed=1;manual_clock=0;load();real=0;
    assert(ui_language==LANG_UK && input_language==LANG_EN && tap_speed==0 && manual_clock);
    load_preferences("4 -2 9 -9");
    assert(ui_language==LANG_UK && manual_clock);
    send_keys("3e");
    assert(!manual_clock && !sim_offset);
    load_preferences("0 -1 1 0");
    assert(default_mode(0)==0 && page==HOME);
    real=1;save();real=0;
    puts("Three languages, Ukrainian keypad, timing, persistence, leap dates and manual clock OK");
}
int main(void){
    booting=0;real=0;menu_sound=0;physical_key=1;tick=999;wallpaper();
    text_test();
    keypad_test();
    regional_test();
    style_test();
    checklist_test();
    load_motion("0");assert(icon_mode==MOTION_JUMP);
    load_motion("1");assert(icon_mode==MOTION_JUMP);
    send_keys("o475");
    assert(page==ICON_MODES && sel==MOTION_JUMP && count==4 && icon_moving());
    send_keys("D");assert(sel==MOTION_LIVE && icon_mode==MOTION_JUMP);
    tick+=1000;assert(!icon_moving());
    send_keys("l");assert(icon_moving()&&page==ICON_MODES && panel_owner<0);
    send_keys("r");assert(page==DISPLAY && sel==4 && icon_mode==MOTION_JUMP);
    static unsigned original[H][W];
    for(int m=0;m<MOTION_COUNT;m++){
        send_keys("5");assert(page==ICON_MODES&&sel==icon_mode);
        char pick[]={'1'+m,0};
        send_keys(pick);
        assert(page==DISPLAY&&icon_mode==m);
        real=1;save();icon_mode=-1;load();assert(icon_mode==m);real=0;
        send_keys("eoD");
        assert(page==MENU&&sel==3&&icon_moving()==(m!=MOTION_OFF));
        memcpy(original,fb,sizeof fb);
        tick+=160;render();assert((memcmp(original,fb,sizeof fb)!=0)==(m!=MOTION_OFF));
        if(m==MOTION_JUMP){
            assert(fb[151][39]==original[156][39]);
            tick+=160;render();assert(!icon_moving()&&!memcmp(original,fb,sizeof fb));
        }
        tick+=ICON_MS;render();assert(!icon_moving());
        if(m!=MOTION_SHINE)assert(!memcmp(original,fb,sizeof fb));
        send_keys("o7");
    }
    send_keys("51e");assert(icon_mode==MOTION_JUMP);
    puts("Four icon modes, preview replay, cancel, persistence and classic 320 ms jump OK");
    send_keys("o407");assert(page==SIM_NETWORK);send_keys("e");
    int radio[2];
    assert(!socketpair(AF_UNIX,SOCK_SEQPACKET,0,radio));
    const char *lte="\r\n+ERAT: 7,0,6,0\r\nOK\r\n",*umts="\r\n+ERAT: 6,0,2,0\r\nOK\r\n";
    for(int target=2;target<=6;target+=4){
        const char *a=target==2?lte:umts,*b=target==2?umts:lte;
        assert(write(radio[1],a,strlen(a))>0);
        assert(write(radio[1],"\r\nOK\r\n",6)==6);
        assert(write(radio[1],b,strlen(b))>0);
        assert(rat_set(radio[0],target)==target);
        for(int i=0;i<3;i++){
            char reply[64]={0};
            assert(read(radio[1],reply,63)>0);
            assert(!strcmp(reply,i==1?(target==2?"AT+ERAT=2,0\r":"AT+ERAT=6,0\r"):"AT+ERAT?\r"));
        }
    }
    close(radio[0]);close(radio[1]);
    send_keys("o4UUUo");assert(page==UPDATES);
    send_keys("2");assert(page==UPDATE_CONFIRM && update_op==1);
    send_keys("rrUUUUUUo");assert(page==ABOUT);
    send_keys("R");assert(about_tab==1);send_keys("e");
    send_keys("o4614");assert(profile==3 && level==5 && !profile_muted());
    level=4;vibration=0;menu_sound=0;ringtone=2;
    send_keys("15");assert(profile==4 && level==1 && vibration);
    send_keys("12");assert(profile==1 && profile_muted());
    send_keys("14");assert(profile==3 && level==4 && !vibration && !menu_sound && ringtone==2);
    send_keys("e");
    int a=pair_for(0,"TTest\nOne\nTwo");client_sel=1;
    hold_green();assert(!client_private()&&task_parked());send_keys("1");
    int b=pair_for(1,"HOther\nMsg");hold_green();assert(count==3);
    send_keys("2");assert(page==CLIENTS&&client_id==0&&client_sel==1&&!strcmp(client_rows[1],"Two"));
    hold_green();send_keys("Dl2");assert(!paused_clients[0]&&paused_clients[1]);send_keys("2");
    assert(client_id==1&&!strcmp(client_rows[0],"Msg"));home();close(a);close(b);
    assert(!task_parked());
    int fd[2];assert(!socketpair(AF_UNIX,SOCK_SEQPACKET,0,fd));
    cta_fd=fd[0];go(CT_APP);hold_green();send_keys("2");
    assert(page==CT_APP&&cta_fd==fd[0]);home();close(fd[1]);
    pid_t child=fork();assert(child>=0);if(!child){alarm(5);for(;;)pause();}
    jpid=child;have_frame=1;rgb[0]=19;go(JAVA);hold_green();
    int status;assert(waitpid(child,&status,WUNTRACED)==child&&WIFSTOPPED(status));
    rgb[0]=42;send_keys("2");assert(page==JAVA&&!java_paused&&rgb[0]==19);
    kill(child,SIGKILL);waitpid(child,NULL,0);jpid=0;home();
    remember_call(0,"123");assert(missed==1);
    send_keys("o");assert(page==HISTORY&&log_type==0&&!missed);home();
    phone_state=INCOMING;assert(!task_event('g',1));phone_state=0;
    assert(!task_due);
    nc=1;strcpy(names[0],"Тест, Кирилл");strcpy(numbers[0],"+70000000000");
    real=1;contacts_transfer(0);assert(!access("Contacts.vcf",R_OK));back();
    nc=0;contacts_transfer(1);assert(nc==1&&!strcmp(names[0],"Тест, Кирилл"));back();
    contacts_transfer(1);assert(nc==1);back();
    profile_store();save();nc=0;level=1;load();
    assert(nc==1&&level==4&&profile==3);
    puts("OTA menus, about, profiles, VCF, missed calls, two clients, CT App and paused Java process OK");
}
