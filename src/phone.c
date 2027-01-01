#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <linux/input.h>
#include <linux/fb.h>
#include <linux/kd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/reboot.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <signal.h>
#include "text-copy.h"
#include "preferences.h"
#include "draw.h"
static int show_functions(void);
static int panel_render(void);
#define soft(l,c,r) soft(show_functions()?tr("Функции"):(l),c,r)
#include "../audio/volume.h"
#include "../modem/sms.h"
static struct sms_request message;
static int sms_fd = -1, physical_key;
static int64_t sms_deadline;

enum Page {
    HOME,
    MENU,
    QUICK,
    MSG,
    BOOK,
    LOG,
    SETTINGS,
    GALLERY,
    MEDIA,
    ORG,
    APPS,
    NET,
    OPTIONS,
    THEME,
    LIGHT,
    INFO,
    EDITOR,
    NUMBER,
    CARD,
    DRAFTS,
    VIEW,
    CALENDAR,
    CALC,
    WATCH,
    LOCK,
    POWER_MENU,
    POWER_OFF,
    RESTART,
    ABOUT,
    NOTEBOOK,
    PHOTO,
    AUDIO,
    FILES,
    IMAGE,
    JAVA,
    READER,
    CAMERA,
    RADIO,
    BROWSER,
    SMS_TO,
    SMS_CONFIRM,
    SMS_WAIT,
    DIAL_CONFIRM,
    MOBILE,
    INBOX,
    SIM_MENU,
    USSD_CHECK,
    USSD_WAIT,
    STK_MENU,
    STK_CONFIRM,
    BLUETOOTH,
    BT_PAIR,
    SOUNDS,
    PROFILES,
    RING_LIST,
    SMS_LIST,
    VOLUME,
    DISPLAY,
    ALARM_SET,
    TIMER_SET,
    HISTORY,
    CONTACT_ACTION,
    ENTRY_ACTION,
    MAIL_ACTION,
    REMOVE,
    PICK_RING,
    WIFI_PANEL,
    DEVICE_ID,
    USB_PANEL,
    ADB_TRUST,
    ADB_FORGET,
    VIEWFINDER,
    GPS_PANEL,
    FM_PANEL,
    WINAMP,
    SPEED_KEYS,
    SPEED_PICK,
    FILE_DELETE,
    DEVELOPERS,
    SHELL_CONFIRM,
    SHELL,
    CT_APP, APP_LIBRARY, APP_CATALOG, APP_REMOVE, WALL_WAIT,
    CLIENTS, CLIENT_FILE, CHROMIUM,
    CHROME_CONFIRM,
    VNC_PANEL,
    HAPP, VPN_SERVERS, MULTITOOL, TASKS, UPDATES, UPDATE_CONFIRM, UPDATE_PROGRESS, TRANSFER, TRANSFER_CONFIRM, SIM_NETWORK, ICON_MODES,
    TODO_LIST, TODO_DELETE, TODO_CLEAR, KEYPAD_LIGHT, SLEEP_STYLE, INTRO_STYLE, STYLE_PREVIEW,
    UI_LANGUAGE, INPUT_LANGUAGE, KEYBOARD_PREFS, KEY_DELAY, KEY_LOCK_DELAY,
    DATE_TIME, TIME_EDIT, DATE_EDIT, PAGE_COUNT
};
// Unregistered pages still use the common menu and the legacy switches.
// List pages can supply items and select while sharing navigation and drawing.
struct screen_ops {
    void (*render)(void);
    void (*press)(char);
    void (*items)(void);
    void (*select)(void);
};
static const struct screen_ops screens[PAGE_COUNT];
static void back(void);
static void home(void);

enum { EDIT_TODO = 11 };
static void todo_screen(void);
static const char *apps[] = {"Сообщения",   "Контакты",   "Журнал",     "Настройки", "Галерея",
                             "Мультимедиа", "Органайзер", "Приложения", "Интернет"};
static const char *days[] = {"Вс", "Пн", "Вт", "Ср", "Чт", "Пт", "Сб"};
static const char *months[] = {"Январь", "Февраль", "Март",     "Апрель",  "Май",    "Июнь",
                               "Июль",   "Август",  "Сентябрь", "Октябрь", "Ноябрь", "Декабрь"};
static const char *modes[] = {"абв", "АБВ", "abc", "ABC", "123", "укр", "УКР"};
static const char *themes[] = {"Nokia S40", "Бирюзовая", "Сиреневая", "Sony Ericsson K800"};
static const int se_items[] = {BROWSER, NET,  APPS,  CAMERA, MSG, MEDIA,
                               FILES,   BOOK, RADIO, LOG,    ORG, SETTINGS};
static const int se_icons[] = {10, 8, 7, 9, 0, 4, 11, 13, 12, 15, 6, 3};
static const char *se_names[] = {"Браузер",   "Интернет",    "Приложения",       "Камера",
                                 "Сообщения", "Мультимедиа", "Диспетчер файлов", "Контакты",
                                 "Связь",     "Вызовы",      "Органайзер",       "Параметры"};
static int64_t pulse;
static int busy_audio_stop;
static void extras_render(void);
static void visit(const char *, int);
static int web_search;
#include "chromium.h"
#include "clients.h"
#include "packages.h"
static void reboot_phone(int shutdown);

static const char *light = "/sys/class/leds/lcd-backlight/brightness";
static int page, sel, depth, stack[16][2], grid = 1, brightness = 70, real, unlock, day, month,
                                           year;
static int charge, charging, wifi, mode, lastkey = -1, tap, editing, viewtype, chosen, job, dim;
static int64_t tick, deadline, last_input, started, elapsed;
#include "wallpaper.h"
static char clocktext[16], datetext[64], notice[256], entry[400], number[36], tmpname[80];
static char notes[24][400], drafts[24][400], names[64][80], numbers[64][36];
static int nn, nd, nc;
// One-based contact indexes, kept in sync on deletion. Zero means unused.
static int speed_contact[9], speed_index;
static char speed_labels[9][96], speed_title[48], pending_digit;
static int64_t digit_due;
static struct tm today;
static int64_t now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
static int readnum(const char *file, int fallback) {
    FILE *f = fopen(file, "r");
    int value;
    if (!f)
        return fallback;
    int ok = fscanf(f, "%d", &value);
    fclose(f);
    return ok == 1 ? value : fallback;
}
static void led(int level) {
    if (!real)
        return;
    FILE *f = fopen(light, "w");
    if (f) {
        fprintf(f, "%d\n", level * 255 / 100);
        fclose(f);
    }
}
#include "keypad-light.h"
#include "slots.h"
#include "headset.h"
#include "accdet.h"
static void info(const char *s);
#include "torch.h"
static int bt_ready;
static void bt_poll(void);
#include <dirent.h>
#include "system-clock.h"
static void stats(void) {
    if (real && page != BLUETOOTH && page != BT_PAIR) bt_poll();
    int torch = readnum(torch_device, -1);
    if (torch >= 0) torch_on = !!torch;
    cellular();
    clock_labels_refresh();
    charge = readnum("/sys/class/power_supply/battery/capacity", -1);
    FILE *f = fopen("/sys/class/power_supply/battery/status", "r");
    char s[32];
    charging = f && fgets(s, sizeof(s), f) && !strncmp(s, "Charging", 8);
    if (f)
        fclose(f);
    wifi = readnum("/sys/class/net/wlan0/carrier", 0);
}
static void wifi_icon(int cx, unsigned color) {
    // Supersample the arcs at four times the display resolution.
    for (int y = -14; y <= 2; ++y)
        for (int x = -11; x <= 11; ++x) {
            int coverage = 0;
            for (int dy = -3; dy <= 3; dy += 2)
                for (int dx = -3; dx <= 3; dx += 2) {
                    int u = x*8 + dx, v = y*8 + dy, r = u*u + v*v;
                    if (r <= 15*15 || (v < 0 && abs(u)*4 <= -v*5 &&
                        ((r >= 32*32 && r <= 48*48) || (r >= 63*63 && r <= 79*79) ||
                         (r >= 94*94 && r <= 110*110)))) ++coverage;
                }
            if (coverage) box(cx+x, 16+y, 1, 1, color, coverage*255/16);
        }
}
static void header(const char *title, int index) {
    if (nth_v3()) {
        if (page==HOME || page==LOCK) {
            for(int y=0;y<108;y++) box(0,y,240,1,0x020910,155-y*145/108);
        } else box(0,0,240,48,mix(nth.title,0,112),225);
    }
    if (SE)
        box(0, 0, 240, 21, 0x040a15, 245);
    for (int i = 0; i < 2; i++) {
        int x = 2 + i * 33;
        unsigned colour = SE ? (i ? 0xb5e990 : 0x8ddbf4) : WHITE;
        text(x, 16, 0, colour, i ? "2" : "1");
        for (int j = 0; j < 5; j++) {
            int h = 3 + j * 3;
            box(x + 9 + j * 4, 18 - h, 3, h, colour, j < slots[i].bars ? 255 : 70);
        }
    }
    if (SE) {
        if (wifi)
            wifi_icon(79, 0xb2e9ff);
        if (bt_ready) sprite(status_bt,99,10,17);
        if (page != HOME && page != LOCK)
            right(200, 16, 0, WHITE, clocktext);
        box(208, 4, 28, 13, WHITE, 220);
        box(209, 5, 26, 11, 0x0b2535, 255);
        box(206, 7, 2, 7, WHITE, 200);
        if (charge >= 0) {
            box(234 - charge / 4, 6, charge / 4, 9, 0x54cd15, 255);
            box(234 - charge / 4, 7, charge / 4, 3, WHITE, 135);
        }
        if (charging)
            sprite(status_bolt, 222, 10, 13);
        headset_icon(page == HOME || page == LOCK ? 189 : 118);
        if (title)
            center(120, 43, 3, 0xbbe6ff, title);
        return;
    }
    box(68, 5, 24, 13, WHITE, 255);
    box(92, 8, 2, 7, WHITE, 255);
    box(69, 6, 22, 11, 0x346798, 255);
    if (charge >= 0) {
        int w = charge * 20 / 100;
        for (int j = 0; j < 9; j++)
            box(70, 7 + j, w, 1, mix(0xb9f74d, charge < 15 ? 0xeb3610 : 0x239d32, j * 30), 255);
        box(70, 8, w, 2, WHITE, 125);
    }
    if (charging)
        sprite(status_bolt, 80, 11, 13);
    if (wifi)
        wifi_icon(bt_ready ? 108 : 120, WHITE);
    if (bt_ready) sprite(status_bt,130,10,17);
    headset_icon(141);
    if (page == LOCK)
        text(wired_headphones ? 157 : 145, 17, 0, WHITE, tr("Блок."));
    if (page != HOME && page != LOCK)
        right(238, 18, 2, nth_v3()?WHITE:INK, clocktext);
    if (title) {
        text(3, 43, 2, WHITE, title);
        if (index > 0) {
            char buf[20];
            snprintf(buf, sizeof buf, "%d", index);
            right(236, 43, 1, WHITE, buf);
        }
    }
}
#include "alerts.h"
#include "symlinux.h"
static int unread;
static const char *call_groups[] = {"Пропущенные", "Принятые", "Набранные номера"};
struct log_entry {
    char num[20];
    long long stamp;
    int type;
};
static struct log_entry logbook[48];
static int nlog, log_type, log_index[48];
static char log_labels[48][88], prefill[17], mail_from[96];
static int replace_entry = -1, remove_type;
static int import_sms;
static char selected_ring[1100];
static void remember_call(int type, const char *num) {
    if(type==0 && missed<999)missed++;
    if (nlog < 48)
        nlog++;
    memmove(logbook + 1, logbook, (nlog - 1) * sizeof *logbook);
    logbook[0].stamp = time(NULL);
    logbook[0].type = type;
    snprintf(logbook[0].num, sizeof logbook[0].num, "%.19s", num);
}
static const char *contact_name(const char *num) {
    for (int i = 0; i < nc; i++)
        if (*num && !strcmp(num, numbers[i]))
            return names[i];
    return *num ? num : tr("Скрытый номер");
}
static void media_widget(void);
static int sms_visible(void);
static void sms_notice_draw(void);
static void standby(void) {
    header(NULL, 0);
    torch_indicator();
    if (profile && page != LOCK)
        text(SE ? (bt_ready ? 109 : 104) : wired_headphones ? 157 : 145, 17, 0, WHITE, ((const char*[]){"",tr("Вибр"),tr("Тихо"),tr("Ул."),tr("Встр"),tr("Мой")})[profile]);
    if (alarm_enabled || alarm_again || timer_end)
        sprite(timer_end ? status_timer : status_alarm, SE ? 148 : 200, 10, 17);
    if (unread) {
        int x = SE ? 170 : 222;
        box(x-8, 5, 16, 11, 0xffe59c, 255);
        for (int i = -7; i <= 7; i++) {
            int y = 11 - abs(i)*3/4;
            dot(x+i, y, 0x61431d, 240);
            dot(x+i, y+1, 0x61431d, 95);
        }
    }
    int banner = sms_visible();
    int call_banner=page==HOME && !banner && missed;
    if(page==HOME && !banner && !missed && toast_end<0)toast_end=tick+9000;
    int note=page==HOME && !banner && !missed && tick<toast_end;
    if(call_banner||note){
        char b[112];
        if(call_banner)snprintf(b,sizeof b,tr("Пропущено вызовов  %d"),missed);
        else snprintf(b,sizeof b,"%s",toast_text);
        box(8,131,224,56,0x04162b,235);
        box(8,131,3,56,call_banner?0xff8c68:0x70e4cc,255);
        wrap(b,154,0,203,178,WHITE);
    }
    if (page == HOME && !banner && !call_banner && !note) media_widget();
    if (SE && page == HOME) {
        standby_slots();
        right(232, 249, 4, WHITE, clocktext);
        right(232, 274, 1, WHITE, datetext);
        if (banner) {
            sms_notice_draw();
            soft(tr("Вход."), tr("Читать"), tr("Скрыть"));
        } else if(call_banner)soft(tr("Журнал"),tr("Вызовы"),tr("Скрыть"));
        else soft(tr("Актив"), tr("Меню"), tr("Имена"));
        return;
    }
    right(238, 45, 4, INK, clocktext);
    right(237, 44, 4, WHITE, clocktext);
    text(4, 43, 2, WHITE, "SymLinux");
    standby_slots();
    right(236, 65, 0, WHITE, datetext);
    if (banner) sms_notice_draw();
    if (page == LOCK) {
        selection(8, 203, 224, 69, 0);
        center(120, 230, 2, INK, tr("Клавиатура"));
        center(120, 254, 1, INK, unlock ? tr("Нажмите *") : tr("заблокирована"));
        soft(tr("Откл. бл."), "", "");
    } else if (banner)
        soft(tr("Вход."), tr("Читать"), tr("Скрыть"));
    else if(call_banner)soft(tr("Журнал"),tr("Вызовы"),tr("Скрыть"));
    else soft(tr("Актив"), tr("Меню"), tr("Имена"));
}
static int count;
static const char *labels[66], *title;
static char statusline[160];
static pid_t usb_worker;
static int qr_mode(void) {return page==VIEWFINDER && depth && stack[depth-1][0]==HAPP;}
#include "clipboard.h"
#include "vnc.h"
#include "happ.h"
static int usb_mode, usb_popup;
static const int usb_modes[] = {1, 2, 4, 3};
static const char *usb_names[] = {"mtp", "net", "adb", "charge"};
#include "sim-menu.h"
#include "connections.h"
#include "nth-menu.h"
#include "icon-motion.h"
#include "gallery-gif.h"
#include "saver.h"
static void items(void) {
    count = 0;
    title = "";
    if (screens[page].items) {
        screens[page].items();
        return;
    }
#define ITEM(s) labels[count++] = (s)
    if (page >= MSG && page <= NET)
        title = tr(apps[page - MSG]);
    switch (page) {
    case MENU:
        title = tr("Меню");
        if (SE) {
            for (int i = 0; i < 12; i++)
                ITEM(tr(se_names[i]));
        } else
            for (int i = 0; i < 9; i++)
                ITEM(tr(apps[i]));
        break;
    case QUICK:
        title = tr("Актив");
        ITEM(tr("Блок. клавиатуры"));
        ITEM(tr("Калькулятор"));
        ITEM(tr("Календарь"));
        ITEM(tr("Диктофон"));
        ITEM(tr("Яркость"));
        ITEM(tr("Питание"));
        ITEM(tr("Звуки"));
        ITEM(tr("Будильник"));
        ITEM(tr("Таймер"));
        ITEM(tr("SIM-карты"));
        ITEM(tr("Открытые приложения"));
        ITEM(torch_label());
        break;
    case MSG:
        ITEM(tr("Создать сообщение"));
        ITEM(tr("Черновики"));
        ITEM(unread ? tr("Входящие *") : tr("Входящие"));
        break;
    case INBOX:
        title = tr("Входящие");
        for (int i = 0; i < mailcount; i++)
            ITEM(mailtitle[i]);
        break;
    case STK_MENU:
        title = *stk_title && width(2, stk_title) < 212 ? stk_title : tr("Меню оператора");
        for (int i = 0; i < stk_count; i++)
            ITEM(stk_items[i]);
        if (stk_kind == 33)
            ITEM(tr("Прочитать"));
        break;
    case SIM_MENU:
        title = tr("SIM-меню");
        ITEM(slots[0].label);
        ITEM(slots[1].label);
        ITEM(tr("SIM1  Баланс *105#"));
        ITEM(tr("SIM1  Запрос USSD"));
        ITEM(tr("SIM1  Мобильная сеть"));
        ITEM(tr("SIM1  Меню оператора"));
        ITEM(tr("SIM1  Режим сети"));
        break;
    case SIM_NETWORK:
        title = rat_pid ? tr("Проверка сети…") : tr("Сеть SIM1");
        ITEM(tr("Текущий режим"));
        ITEM(tr("3G/2G для звонков"));
        ITEM(tr("4G/3G/2G авто"));
        break;
    case SPEED_KEYS:
        title = tr("Быстрый набор");
        for (int i = 0; i < 9; i++) {
            int n = speed_contact[i];
            snprintf(speed_labels[i], sizeof speed_labels[i], "%d   %s", i+1,
                     n > 0 && n <= nc ? names[n-1] : tr("Свободно"));
            ITEM(speed_labels[i]);
        }
        break;
    case SPEED_PICK:
        snprintf(speed_title, sizeof speed_title, tr("Клавиша %d"), speed_index+1);
        title = speed_title;
        for (int i = 0; i < nc; i++) ITEM(names[i]);
        if (speed_contact[speed_index]) ITEM(tr("Снять назначение"));
        if (nc < 64) ITEM(tr("Создать контакт"));
        break;
    case BOOK:
        ITEM(tr("Добавить контакт"));
        for (int i = 0; i < nc; i++)
            ITEM(names[i]);
        break;
    case LOG:
        for (int i = 0; i < 3; i++)
            ITEM(tr(call_groups[i]));
        break;
    case HISTORY:
        title = tr(call_groups[log_type]);
        for (int i = 0; i < nlog; i++)
            if (logbook[i].type == log_type) {
                time_t stamp = logbook[i].stamp;
                struct tm local;
                localtime_r(&stamp, &local);
                snprintf(log_labels[i], sizeof log_labels[i], "%02d.%02d %02d:%02d  %.60s",
                         local.tm_mday, local.tm_mon + 1, local.tm_hour, local.tm_min,
                         contact_name(logbook[i].num));
                log_index[count] = i;
                ITEM(log_labels[i]);
            }
        break;
    case CONTACT_ACTION:
        title = tr("Контакт");
        ITEM(tr("Написать SMS"));
        ITEM(tr("Изменить"));
        ITEM(tr("Удалить"));
        ITEM(tr("Копировать номер"));
        break;
    case ENTRY_ACTION:
        title = viewtype ? tr("Заметка") : tr("Черновик");
        ITEM(tr("Изменить"));
        ITEM(tr("Удалить"));
        ITEM(tr("Копировать"));
        break;
    case MAIL_ACTION:
        title = tr("Сообщение");
        ITEM(tr("Ответить"));
        ITEM(tr("Позвонить"));
        ITEM(tr("В контакты"));
        ITEM(tr("Удалить"));
        ITEM(tr("Копировать"));
        break;
    case SOUNDS:
        title = tr("Звуки");
        sound_labels();
        for (int i = 0; i < 5; i++)
            ITEM(sound_rows[i]);
        ITEM(tr("MP3 для звонка"));
        ITEM(menu_sound&&!profile_muted()?tr("Звук меню вкл."):tr("Звук меню выкл."));
        break;
    case PROFILES:
        title = tr("Профиль");
        for (int i = 0; i < PROFILE_COUNT; i++)
            ITEM(tr(profiles[i]));
        break;
    case RING_LIST:
    case SMS_LIST:
        title = page == RING_LIST ? tr("Мелодия звонка") : tr("Сигнал SMS");
        for (int i = 0; i < 3; i++)
            ITEM(tr(melodies[i]));
        if ((page == RING_LIST ? ringtone : sms_tone) == 3 ||
            (real && !access(clips[3 + (page == SMS_LIST)], R_OK)))
            ITEM(tr(melodies[3]));
        ITEM(tr("Импорт MP3…"));
        break;
    case DISPLAY:
        title = tr("Экран");
        snprintf(sound_rows[5], 80, tr("До сна: %d с"), screen_time);
        if (lock_seconds)
            snprintf(sound_rows[6], 80, tr("Автоблок.: %d с"), lock_seconds);
        else
            copy_text(sound_rows[6], sizeof sound_rows[6], tr("Автоблок.: выкл."));
        ITEM(sound_rows[5]);
        ITEM(sound_rows[6]);
        ITEM(tr("Обои и GIF"));
        ITEM(tr("Яркость"));
        ITEM(tr("Анимация иконок"));
        ITEM(tr("Подсветка клавиш"));
        ITEM(tr(paper_label[SLEEP_PAPER]));
        ITEM(tr(paper_label[BOOT_PAPER]));
        break;
    case SETTINGS:
        ITEM(tr("Темы"));
        ITEM(tr("Яркость дисплея"));
        ITEM(tr("Вид главного меню"));
        ITEM(tr("Блок. клавиатуры"));
        ITEM(tr("USB-подключение"));
        ITEM(tr("Звуки"));
        ITEM(tr("Экран"));
        ITEM(tr("Память"));
        ITEM(tr("Питание"));
        ITEM(tr("SIM-карты"));
        ITEM(tr("Об устройстве"));
        ITEM("Wi-Fi");
        ITEM("Bluetooth");
        ITEM(tr("Язык меню"));
        ITEM(tr("Дата и время"));
        ITEM(tr("Клавиатура"));
        if(DEVICE_OTA)ITEM(tr("Обновление ПО"));
        ITEM(tr("Перенос контактов"));
        ITEM(tr("Для разработчиков"));
        break;
    case DEVELOPERS:
        title = tr("Для разработчиков");
        ITEM("Shell");
        ITEM(vnc_ready ? tr("VNC (включён)") : "VNC");
        ITEM(tr("Мультитул"));
        break;
    case VNC_PANEL:
        title=vnc_ready?(vnc_auth?tr("VNC с паролем"):tr("VNC без пароля")):vnc_wifi?tr("VNC по Wi-Fi"):tr("VNC по USB");
        ITEM(vnc_ready?tr("Сменить пароль"):tr("Вкл. с паролем"));
        ITEM(tr("Вкл. без пароля"));
        ITEM(tr("Выключить"));
        ITEM(vnc_endpoint());
        ITEM(vnc_wifi?tr("Перейти на USB"):tr("Перейти на Wi-Fi"));
        break;
    case POWER_MENU:
        title = tr("Питание");
        ITEM(tr("Выключить"));
        ITEM(tr("Перезагрузить"));
        break;
    case USB_PANEL:
        title = usb_worker ? tr("Подключение…") : usb_popup ? tr("USB подключён") : tr("Режим USB");
        usb_mode = readnum("/run/usb-mode", 0);
        ITEM(tr("Файлы (MTP)"));
        ITEM(tr("USB-сеть (RNDIS)"));
        ITEM(tr("Отладка USB (ADB)"));
        ITEM(tr("Только зарядка"));
        if (!usb_popup && !access("/run/phone/.adb-trusted", F_OK))
            ITEM(tr("Забыть ПК ADB"));
        break;
    case GALLERY:
        ITEM(tr("Изображения"));
        ITEM(tr("Все файлы"));
        ITEM(tr("Обои и GIF"));
        ITEM(tr("Записи диктофона"));
        ITEM(tr("Камера"));
        ITEM(tr("Видео"));
        ITEM(tr("Снимки экрана"));
        break;
    case PHOTO:
        title = tr("Фоновые рисунки");
        for (int i = 0; i < 4; i++)
            ITEM(tr(backgrounds[i]));
        ITEM(tr("Как в теме"));
        ITEM(tr("Фото или GIF…"));
        break;
    case MEDIA:
        ITEM(tr("Диктофон"));
        ITEM(tr("Записи диктофона"));
        ITEM(tr("Музыка"));
        ITEM(tr("Звуки"));
        ITEM(tr("Галерея"));
        ITEM(tr("Видео"));
        ITEM(tr("FM-радио"));
        ITEM("Winamp");
        break;
    case ORG:
        ITEM(tr("Календарь"));
        ITEM(tr("Заметки"));
        ITEM(tr("Калькулятор"));
        ITEM(tr("Секундомер"));
        clock_labels();
        ITEM(alarm_label);
        ITEM(timer_label);
        ITEM("GPS");
        ITEM(torch_label());
        ITEM(tr("Список дел"));
        break;
    case APPS:
        ITEM(tr("Калькулятор"));
        ITEM(tr("Секундомер"));
        ITEM(tr("Заметки"));
        ITEM(tr("Об устройстве"));
        ITEM("Java ME");
        ITEM(tr("Файлы"));
        ITEM(tr("Камера"));
        ITEM(tr("Связь"));
        ITEM(tr("Галерея"));
        ITEM("MRE");
        ITEM("CT Apps");
        if (!access("/ct07-system/ct07-art/launch", X_OK)) ITEM("Android APK");
        break;
    case APP_LIBRARY:
    case APP_CATALOG:
        title=page==APP_LIBRARY?"CT Apps":tr("Установка");
        for(int i=0;i<PKG_COUNT;i++){
            if(!access(pkg_source(i),X_OK) && pkg_installed(i)==(page==APP_LIBRARY)){
                pkg_rows[count]=i;
                ITEM(pkg_title(i));
            }
        }
        if(page==APP_LIBRARY){
            ITEM("Java ME");
            ITEM(tr("Файлы CT Apps"));
            ITEM(tr("Установить…"));
        }else ITEM(tr("Из файла JAR / CT App"));
        break;
    case APP_REMOVE:
        title=tr("Удалить приложение?");
        ITEM(pkg_title(pkg_selected));
        ITEM(tr("Отмена"));
        break;
    case WIFI_PANEL:
        title = "Wi-Fi";
        ITEM(wifi_pid ? tr("Подождите…") : wifi ? tr("Отключиться") : tr("Подключиться"));
        ITEM(tr("Состояние сети"));
        ITEM(wifi_scanned ? tr("Поиск сетей…") : tr("Искать сети"));
        for (int i = 0; i < profile_count; i++)
            ITEM(wifi_profiles[i]);
        break;
    case NET:
        ITEM("Wi-Fi");
        ITEM(tr("Состояние сети"));
        ITEM(tr("Браузер"));
        ITEM(tr("Связь"));
        ITEM(tr("Мобильная сеть"));
        ITEM(vpn_tun()?"Happ VPN (TUN)":"Happ VPN");
        break;
    case HAPP:
        title=vpn_importing?tr("Импорт…"):vpn_stopping?tr("Отключение…"):vpn_tun()?tr("Туннель активен"):vpn_pid?tr("Запуск…"):"Happ VPN";
        ITEM(vpn_pid?tr("Отключить"):tr("Включить"));
        ITEM(vpn_label);
        ITEM(tr("Сканировать QR"));
        ITEM(tr("Из буфера"));
        ITEM(tr("Из файла Happ.txt"));
        ITEM(tr("Обновить подписку"));
        ITEM(tr("Очистить буфер"));
        ITEM(tr("Как подключить"));
        break;
    case VPN_SERVERS:
        title=tr("Сервер VLESS");
        for(int i=0;i<vpn_count;i++)ITEM(vpn_servers[i]);
        break;
    case BROWSER:
        title = tr("Браузер");
        ITEM(tr("Адрес или поиск"));
        ITEM(tr("Википедия"));
        ITEM("Hacker News");
        ITEM(tr("Поиск DuckDuckGo"));
        ITEM(tr("Загрузки"));
        ITEM(chrome_text || access(CHROME_DIR "/chrome",X_OK) ? tr("Режим: текстовый") : tr("Режим: Chromium"));
        if (pkg_installed(PIPE_ID)) ITEM("notPipe (YouTube)");
        break;
    case CAMERA:
        title = tr("Камера");
        ITEM(tr("Основная камера"));
        ITEM(tr("Фронтальная камера"));
        ITEM(tr("Видео · основная"));
        ITEM(tr("Видео · фронтальная"));
        break;
    case RADIO:
        title = tr("Связь");
        ITEM(slots[0].label);
        ITEM(slots[1].label);
        ITEM("Wi-Fi");
        ITEM("Bluetooth");
        ITEM(tr("Мобильная сеть"));
        ITEM(tr("SIM-меню"));
        ITEM(tr("Сотовый модем"));
        ITEM(tr("USB-подключение"));
        ITEM("GPS");
        break;
    case OPTIONS:
        title = tr("Вид гл. меню");
        ITEM(tr("Список"));
        ITEM(tr("Таблица с подписями"));
        break;
    case THEME:
        title = tr("Темы");
        for (int i = 0; i < 4; i++)
            ITEM(tr(themes[i]));
        if (real && !access(NTH_FILE, R_OK)) ITEM(tr("Моя тема NTH"));
        for (int i=0;i<nth_count;i++) ITEM(nth_labels[i]);
        ITEM(tr("Открыть .nth"));
        break;
    case NOTEBOOK:
        title = tr("Заметки");
        ITEM(tr("Создать заметку"));
        for (int i = 0; i < nn; i++)
            ITEM(notes[i]);
        break;
    case DRAFTS:
        title = tr("Черновики");
        for (int i = 0; i < nd; i++)
            ITEM(drafts[i]);
        break;
    }
#undef ITEM
}
static void menu(void) {
    items();
    int ms = (int)(tick - pulse);
    if(page==ICON_MODES){motion_picker(ms);return;}

    if (page == MENU && grid && SE) {
        header(tr(se_names[sel]), 0);
        for (int i = 0; i < 12; i++) {
            int x = 39 + (i % 3) * 81, y = 79 + i / 3 * 60;
            if (i == sel) {
                for (int j = 0; j < 60; j++)
                    box(x - 35, y - 30 + j, 70, 1, mix(0x6877c6, 0x050c1f, j * 4), 166);
                box(x - 32, y - 30, 64, 1, 0xc0cfff, 215);
                box(x - 32, y + 29, 64, 1, 0x655676, 215);
            }
            if(i==sel)focus_icon(se_icons[i],x,y,ms,icon_mode);else icon(se_icons[i],x,y,54);
        }
        soft(tr("Выбрать"), "", tr("Назад"));
        return;
    }
    header(title, sel + 1);
    if (page == MENU && grid) {
        for (int i = 0; i < 9; i++) {
            int x = 39 + i % 3 * 79, y = 50 + i / 3 * 79;
            if (i == sel)
                selection(x - 38, y, 77, 79, 1);
            if(i==sel)focus_icon(i,x,y+29,ms,icon_mode);else menu_icon(i,x,y+29,54);
            int f = 0;
            const char *name = tr(apps[i]);
            if (i == MEDIA - MSG)
                name = tr("Медиа");
            if (i == ORG - MSG)
                name = tr("Органайз.");
            if (i == APPS - MSG)
                name = tr("Прилож.");
            if (ui_language==LANG_UK && i==0) name="Повідомл.";
            if (ui_language==LANG_UK && i==SETTINGS-MSG) name="Налашт.";
            center(x, y + 74, f, i == sel ? INK : nth_v3() ? nth.ink : WHITE, name);
        }
    } else {
        int first = sel < 5 ? 0 : sel - 4;
        if (count > 5 && first > count - 5)
            first = count - 5;
        for (int i = first; i < count && i < first + 5; i++) {
            int y = 50 + 47 * (i - first);
            if (i == sel) {
                if (SE) {
                    for (int j = 0; j < 46; j++)
                        box(1, y + j, 228, 1, mix(0x506475, 0x04070c, j * 6), 240);
                    box(1, y, 228, 1, 0xbde2ff, 200);
                } else
                    selection(1, y, 228, 46, 0);
            }
            int x = 6;
            int idx = page == MENU       ? (SE ? se_icons[i] : i)
                      : page == ORG      ? (int[]){6, 19, 14, 16, 16, 16, 8, 17, 19}[i]
                      : page == SETTINGS ? (int[]){4, 17, 7, 3, 11, 18, 17, 11, 3, 12, 1, 8, 12, 8, 16, 17, DEVICE_OTA?8:1, DEVICE_OTA?1:3, 3}[i]
                      : page == MEDIA    ? (int[]){20, 10, 4, 18, 11, 5, 12, 4}[i]
                      : page == GALLERY  ? (int[]){4, 11, 17, 20, 9, 5, 4}[i]
                      : page == APPS     ? (int[]){14, 16, 19, 3, 7, 11, 9, 12, 4, 14, 7, 14, 20, 10, 0, 0, 18}[i]
                      : page == APP_LIBRARY || page == APP_CATALOG ?
                            (i<count-(page==APP_LIBRARY?3:1) ? (int[]){10,0,0,18,0,5,7,10,7}[pkg_rows[i]] : 7)
                      : page == QUICK    ? (int[]){3, 14, 6, 20, 17, 3, 18, 16, 16, 12, 7, 17}[i]
                      : page == CAMERA   ? 9
                      : page == BOOK     ? 1
                      : page == MSG      ? 0
                      : page == LOG      ? 15
                      : page == RING_LIST || page == SMS_LIST ? 18
                                                              : -1;
            if (idx >= 0) {
                if (page==MENU) menu_icon(idx, 21, y + 23, 28);
                else icon(idx, 21, y + 23, 28);
                x = 40;
            }
            const char *s = labels[i];
            if (((page==SLEEP_STYLE || page==INTRO_STYLE) && i==saver_style[style_target()]) ||
                (page == UI_LANGUAGE && i == ui_language) ||
                (page == INPUT_LANGUAGE && i == input_language+1) ||
                (page == KEY_DELAY && i == tap_speed) ||
                (page == KEY_LOCK_DELAY && i<4 && lock_intervals[i] == lock_seconds) ||
                (page == KEYPAD_LIGHT && i == keypad_mode) ||
                (page == USB_PANEL && i < 4 && usb_modes[i] == usb_mode) || (page == PROFILES && i == profile) || (page == RING_LIST && i == ringtone) ||
                (page == SMS_LIST && i == sms_tone) ||
                (page == PHOTO && i == (background < 0 ? 4 : background==4 ? 5 : background)) ||
                (page == THEME && i == theme)) {
                box(206, y + 18, 11, 11, i == sel && !SE ? INK : WHITE, 235);
                box(208, y + 20, 7, 7, 0x24b884, 255);
            }
            char cut[160];
            if (width(1, s) > 222 - x && width(0, s) > 222 - x) {
                const char *p = s;
                int w = 0;
                while (*p && w < 195 - x)
                    w += glyph(1, &p)->advance;
                snprintf(cut, sizeof cut, "%.*s…", (int)(p - s), s);
                s = cut;
            }
            text(x, y + 28, width(1, s) > 222 - x ? 0 : 1, i == sel && !SE ? INK : WHITE, s);
        }
        if (!count)
            center(120,152,1,WHITE,page==INBOX?tr("Нет входящих SMS"):
                   page==DRAFTS?tr("Нет черновиков"):page==HISTORY?tr("Нет вызовов"):tr("Нет записей"));
        if (count > 5) {
            box(234, 51, 3, 233, WHITE, 90);
            box(233, 51 + sel * 233 / count, 5, 233 / count, WHITE, 255);
        }
    }
    soft(page == MENU                            ? tr("Функции")
         : page == RING_LIST || page == SMS_LIST ? tr("Слушать")
                                                 : "",
         count ? tr("Выбрать") : "", page == MENU ? tr("Выйти") : tr("Назад"));
}
static char calc[20] = "0", op;
static double acc;
static int fresh = 1;
static void calendar(void) {
    char b[80];
    snprintf(b, sizeof b, "%s %d", tr(months[month]), year);
    header(tr("Календарь"), 0);
    center(120, 72, 2, WHITE, b);
    struct tm t = {.tm_year = year - 1900, .tm_mon = month, .tm_mday = 1, .tm_hour = 12};
    mktime(&t);
    int shift = (t.tm_wday + 6) % 7;
    t.tm_mon++;
    t.tm_mday = 0;
    mktime(&t);
    selection(4, 82, 232, 199, 0);
    for (int i = 0; i < 7; i++)
        center(21 + 33 * i, 103, 1, i < 5 ? INK : 0xa0392c, tr(days[(i + 1) % 7]));
    for (int i = 0; i < t.tm_mday; i++) {
        int x = 21 + 33 * ((shift + i) % 7), y = 131 + 28 * ((shift + i) / 7);
        int here = i + 1 == day && month == today.tm_mon && year == today.tm_year + 1900;
        if (here)
            box(x - 15, y - 20, 31, 26, 0x0757b9, 255);
        snprintf(b, sizeof b, "%d", i + 1);
        center(x, y, 1, here ? WHITE : INK, b);
    }
    soft("", tr("Сегодня"), tr("Назад"));
}
#include "telephone.h"
#include "identity.h"
#include "rat.h"
#include "camera.h"
#include "gps.h"
#include "bluetooth.h"
#include "adb-pair.h"
#include "player.h"
static pid_t audio_pid;
#include "fm.h"
static void browse(int type);
#include "winamp.h"
#include "multitool.h"
static int sleeping;
#include "ctapp.h"
#include "sms-notice.h"
static void shell_screen(void);
static void shell_close(void);
static int symbol_page, symbol_sel;
static int editor_secret(void) {
    return editing == 5 || editing == 8 || (editing == 10 && client_mode != 'N' && client_mode != 'U' && client_mode != 'S' && client_mode != 'G') ||
           (editing == 7 && client_mode == 'B');
}
static void client_confirm_screen(void);
static void render(void) {
    if(panel_render())return;
    memcpy(fb, (page==HOME || page==LOCK) && wall_count ? wall_pixels : nth_v3() && page==MENU && grid ? nth_grid :
           theme==4 && page!=HOME && page!=LOCK ? nth_menu : paper, sizeof fb);
    char b[256];
    if (alerting && !phone_state && page != SMS_WAIT) {
        alert_screen();
        return;
    }
    if (!phone_state && page == AUDIO && winamp && music_active()) {
        amp_screen();
        return;
    }
    if (page == STK_CONFIRM && !phone_state) {
        header(tr("Команда SIM1"), 0);
        selection(4, 76, 232, 175, 0);
        if (depth)
            wrap(stk_items[stack[depth - 1][1]], 107, 1, 168, 215, INK);
        center(120, 207, 1, INK, tr("Возможна оплата"));
        soft("", tr("Да"), tr("Назад"));
        return;
    }
    if ((page == USSD_CHECK || page == USSD_WAIT) && !phone_state) {
        header(tr("Запрос USSD"), 0);
        selection(4, 77, 232, 153, 0);
        center(120, 119, width(2, number) > 216 ? 1 : 2, INK, number);
        center(120, 160, 1, INK, page == USSD_WAIT ? tr("Ожидание сети…") : tr("Запрос через SIM1"));
        if (page == USSD_CHECK)
            center(120, 192, 1, INK, tr("Возможна оплата"));
        soft("", page == USSD_CHECK ? tr("Да") : "", tr("Отмена"));
        return;
    }
    if (phone_state || page == DIAL_CONFIRM) {
        draw_call();
        return;
    }
    if (page == MOBILE) {
        draw_data();
        return;
    }
    if (screens[page].render) {
        screens[page].render();
        return;
    }
    switch (page) {
    case CT_APP:
        cta_render();
        break;
    case HOME:
    case LOCK:
        standby();
        break;
    case FILES:
    case FILE_DELETE:
    case READER:
    case IMAGE:
    case JAVA:
        extras_render();
        break;
    case CALENDAR:
        calendar();
        break;
    case REMOVE:
    case PICK_RING:
        header(page == REMOVE ? tr("Удалить?") : import_sms ? tr("Сигнал SMS") : tr("Мелодия звонка"), 0);
        selection(4, 83, 232, 146, 0);
        wrap(page == PICK_RING  ? (import_sms ? tr("Использовать этот MP3 для SMS?") : tr("Использовать этот MP3 для звонков?"))
             : remove_type == 1 ? tr("Удалить контакт?")
             : remove_type == 2 ? tr("Удалить заметку?")
             : remove_type == 3 ? tr("Удалить черновик?")
                                : tr("Удалить SMS?"),
             120, 1, 206, 214, INK);
        soft("", tr("Да"), tr("Отмена"));
        break;
    case LIGHT:
        header(tr("Яркость"), 0);
        snprintf(b, sizeof b, "%d%%", brightness);
        center(120, 120, 4, WHITE, b);
        for (int i = 0; i < 10; i++)
            box(21 + i * 20, 165 - i * 4, 17, 18 + i * 4, i < brightness / 10 ? WHITE : INK, 205);
        center(120, 226, 1, INK, tr("←   Изменить   →"));
        soft("", tr("Готово"), tr("Назад"));
        break;
    case INFO:
    case POWER_OFF:
    case RESTART:
        header(page == INFO ? tr("Информация") : page == POWER_OFF ? tr("Выключение") : tr("Перезагрузка"), 0);
        selection(4, 83, 232, 146, 0);
        wrap(page == INFO ? notice : page == POWER_OFF ? tr("Выключить телефон?\nОтключите зарядку.") : tr("Перезагрузить телефон?"), 114, 1, 214, 220, INK);
        soft("", page == INFO ? tr("ОК") : tr("Да"), page == INFO ? tr("Назад") : tr("Нет"));
        break;
    case NUMBER:
    case CARD:
        header(page == NUMBER ? tr("Набор номера") : tr("Контакт"), 0);
        if (page == CARD)
            center(120, 80, width(2, names[chosen]) > 224 ? 0 : 2, WHITE, names[chosen]);
        selection(4, 96, 232, 126, 0);
        wrap(page == CARD ? numbers[chosen] : number, 134, 3, 210, 216, INK);
        soft(page == NUMBER ? tr("Сохр.") : tr("Ещё"),
             page == NUMBER && ussd_valid(number) ? "USSD" : tr("Вызов"),
             page == NUMBER && *number ? tr("Стереть") : tr("Назад"));
        break;
    case SMS_TO:
    case SMS_CONFIRM:
    case SMS_WAIT:
        header(page == SMS_TO     ? tr("Получатель")
               : page == SMS_WAIT ? tr("Отправка SMS")
                                  : tr("Отправить SMS?"),
               0);
        selection(4, 64, 232, 189, 0);
        center(120, 101, width(2, message.number) > 215 ? 1 : 2, INK,
               *message.number ? message.number : tr("Номер телефона"));
        if (page == SMS_TO) {
            center(120, 154, 1, INK, tr("*  ввести +"));
            center(120, 188, 1, INK, tr("От 7 до 15 цифр"));
            soft("", tr("Далее"), *message.number ? tr("Стереть") : tr("Назад"));
        } else if (page == SMS_CONFIRM) {
            center(120, 145, 1, INK, tr("1 SMS по тарифу SIM"));
            center(120, 184, 1, INK, tr("Зелёная кнопка"));
            center(120, 206, 1, INK, tr("для отправки"));
            soft("", "", tr("Отмена"));
        } else
            center(120, 161, 1, INK, tr("Ожидание сети…"));
        break;
    case EDITOR:
    case VIEW: {
        int edit = page == EDITOR;
        const char *s = edit ? entry : viewtype ? notes[chosen] : drafts[chosen];
        char hidden[sizeof entry];
        if (edit && editor_secret()) {
            memset(hidden, '*', strlen(entry));
            hidden[strlen(entry)] = 0;
            if (lastkey >= 0 && mode != 4 && tick < deadline && *entry) {
                size_t at = strlen(entry)-1;
                while (at && (entry[at] & 0xc0) == 0x80) --at;
                copy_text(hidden + at, sizeof hidden - at, entry + at);
            }
            s = hidden;
        }
        header(edit       ? (editing == EDIT_TODO ? tr("Дело")
                             : editing==10 ? client_data+1
                             : editing==9 ? (client_mode=='M'?tr("Поиск трека"):client_id==0?(client_mode=='H'?tr("Личное QMS"):reply_fd>=0?tr("Ответ + фото"):tr("Ответ в теме")):tr("Сообщение"))
                             : editing == 8 ? tr("Пароль VNC")
                             : editing == 5   ? tr("Пароль Wi-Fi")
                             : editing == 7   ? tr("Текст для сайта")
                             : editing == 4   ? (web_search ? tr("Поиск") : tr("Адрес / поиск"))
                             : editing == 2 ? tr("Имя")
                             : editing == 3 ? tr("Номер")
                             : editing      ? tr("Заметка")
                                            : tr("Сообщение"))
               : viewtype ? tr("Заметка")
                          : tr("Черновик"),
               0);
        if (edit)
            right(235, 43, 1, WHITE, modes[mode]);
        selection(4, 55, 232, 214, 0);
        if(edit && editing==10 && client_id==0 && client_mode=='G' && client_count==100){
            for(int y=0;y<100;y++){
                const char *line=client_rows[y];
                if(strlen(line)!=240)continue;
                for(int x=0;x<240;x++){
                    unsigned v=(unsigned char)line[x]-'A';
                    if(v<16)fb[y+125][x]=v*0x111111;
                }
            }
        }
        int count = 0;
        for (const char *p = s; *p; glyph(1, &p))
            count++;
        snprintf(b, sizeof b, edit && !editing ? "%d/70" : "%d", count);
        right(226, 263, 0, INK, b);
        if (edit && editing != 3)
            text(12, 263, 0, INK, tr("* Знаки    # Язык"));
        int x = 12, y = 80;
        if(edit){
            const char *rows[9]={s};
            int row=0,col=12;
            for(const char *p=s;*p;){
                const char *q=p;
                int w=glyph(1,&p)->advance;
                if(col+w>224){rows[++row%9]=q;col=12;}
                col+=w;
            }
            if(row>=9)s=rows[(row-8)%9];
        }
        for (const char *p = s; *p;) {
            const char *q = p;
            int w = glyph(1, &p)->advance;
            if (x + w > 224) {
                x = 12;
                y += 20;
            }
            char ch[8] = {0};
            memcpy(ch, q, p - q);
            text(x, y, 1, INK, ch);
            x += w;
        }
        if (edit)
            box(x, y - 15, 2, 18, 0x004fb6, 255);
        if (!edit)
            soft(tr("Ещё"), viewtype ? tr("ОК") : "SMS", tr("Назад"));
        else if (!editing)
            soft("SMS", edit ? tr("Сохр.") : tr("ОК"), edit && *entry ? tr("Стереть") : tr("Назад"));
        else
            soft(edit && editing == 4 ? tr("Открыть")
                 : edit               ? tr("Сохр.")
                                      : "",
                 edit ? (editing==9 ? (client_mode=='M'?tr("Искать"):reply_fd>=0?tr("Далее"):tr("Отправ.")) : editing == 2 && !number[0] ? tr("Далее") : tr("Готово")) : tr("ОК"),
                 edit && *entry ? tr("Стереть") : tr("Назад"));
        break;
    }
    case WATCH: {
        int64_t ms = elapsed + (started ? tick - started : 0);
        header(tr("Секундомер"), 0);
        snprintf(b, sizeof b, "%02lld:%02lld.%01lld", (long long)ms / 60000,
                 (long long)ms / 1000 % 60, (long long)ms / 100 % 10);
        center(120, 166, 4, WHITE, b);
        soft(tr("Сброс"), started ? tr("Стоп") : tr("Старт"), tr("Назад"));
        break;
    }
    case CALC:
        header(tr("Калькулятор"), 0);
        selection(4, 65, 232, 74, 0);
        if (op) {
            snprintf(b, sizeof b, "%.8g %c", acc, op);
            right(225, 87, 1, INK, b);
        }
        right(225, 123, width(4, calc) > 207 ? 2 : 4, INK, calc);
        center(120, 177, 3, WHITE, "↑  +");
        center(120, 204, 3, WHITE, "←  *       /  →");
        center(120, 231, 3, WHITE, "↓  −");
        center(120, 267, 0, INK, tr("*  запятая       #  знак"));
        soft(tr("Сброс"), "=", tr("Назад"));
        break;
    case AUDIO:
        if (play_fd >= 0) {
            player_screen();
            break;
        }
        header(job == 3 ? tr("Музыка") : tr("Диктофон"), 0);
        icon(5, 120, 120, 64);
        center(120, 183, 2, WHITE, job == 1 ? tr("Идёт запись…") : tr("Воспроизведение"));
        center(120, 215, 1, WHITE, job == 3 ? tr("Аудио") : wired_headphones == JACK_HEADSET ? tr("Микр. гарнитуры") : tr("До 30 секунд"));
        if (job != 1) {
            snprintf(b, sizeof b, tr("←  Громкость %d / 5  →"), level);
            center(120, 253, 1, WHITE, b);
        }
        soft("", tr("Стоп"), tr("Назад"));
        break;
    default:
        menu();
        break;
    }
}
static void go(int target) {
    if(target==ABOUT)about_tab=0;
    if(target==HAPP)vpn_list();
    if (target == THEME) nth_list();
    if (target == GPS_PANEL) gps_message = NULL;
    if (depth >= 16) {
        memmove(stack + 1, stack + 2, 14 * sizeof stack[0]);
        depth = 15;
    }
    stack[depth][0] = page;
    stack[depth++][1] = sel;
    page = target;
    sel = 0;
    if (target == DIAL_CONFIRM) {
        selected_sim = !slots[0].online && slots[1].online;
        *caller = 0;
    }
    if (target == READER)
        reader_sms = ussd_read = 0;
    if (target == ALARM_SET || target == TIMER_SET)
        time_digits = 0;
    if (target == CALENDAR) {
        day = today.tm_mday;
        month = today.tm_mon;
        year = today.tm_year + 1900;
    }
}
static void back(void) {
    if(page==IMAGE)gif_close();
    if(page==EDITOR && editing==9 && !reply_sending)reply_detach();
    if (page == USB_PANEL)
        usb_popup = 0;
    if (depth) {
        page = stack[--depth][0];
        sel = stack[depth][1];
        if (page == WINAMP && music_active()) {
            page = AUDIO;
            winamp = 1;
        }
    } else
        page = HOME;
}
static void home(void) {
    gif_close();
    if (client_fd>=0){client_close();explicit_bzero(entry,sizeof entry);}
    if (page == SHELL) shell_close();
    if (page == CT_APP) cta_close();
    if (chrome_fd>=0 && !chrome_paused) chrome_close();
    usb_popup = 0;
    clear_identity();
    tone_stop();
    page = HOME;
    sel = depth = unlock = 0;
    number[0] = 0;
}
static void info(const char *s) {
    snprintf(notice, sizeof notice, "%s", s);
    go(INFO);
}
#ifdef SYM_TEST
#define SYM_DATA "data"
#else
#define SYM_DATA "/run/phone/data"
#endif
static void save(void) {
    if (!real)
        return;
    FILE *f = fopen(SYM_DATA ".new", "w");
    if (!f)
        return;
    fprintf(f, "S\t%d\t%d\t%d\n", theme, brightness, grid);
    fprintf(f,"L\t%d %d %d %d\n",ui_language,input_language,tap_speed,manual_clock);
    fprintf(f,"K\t%d\n",menu_sound);
    fprintf(f,"I\t%s\n",motion_ids[icon_mode]);
    fprintf(f, "B\t%d\n", keypad_seconds[keypad_mode]);
    fprintf(f,"Z\t%d\t%d\n",saver_style[SLEEP_PAPER],saver_style[BOOT_PAPER]);
    alert_save(f);
    fprintf(f,"M\t%d\n",missed);
    for (int i=0; i<9; i++)
        if (speed_contact[i]) fprintf(f, "Q\t%d\t%d\n", i+1, speed_contact[i]);
    for (int i = 0; i < nlog; i++)
        fprintf(f, "H\t%d\t%lld\t%s\n", logbook[i].type, logbook[i].stamp, logbook[i].num);
    for (int i = 0; i < nc; i++)
        fprintf(f, "C\t%s\t%s\n", names[i], numbers[i]);
    for (int i = 0; i < nn; i++)
        fprintf(f, "N\t%s\n", notes[i]);
    for (int i = 0; i < nd; i++)
        fprintf(f, "D\t%s\n", drafts[i]);
    if (!fflush(f) && !fsync(fileno(f)) && !ferror(f))
        rename(SYM_DATA ".new", SYM_DATA);
    fclose(f);
}
static void load(void) {
    FILE *f = fopen(SYM_DATA, "r");
    if (!f)
        return;
    char b[512];
    while (fgets(b, sizeof b, f)) {
        b[strcspn(b, "\r\n")] = 0;
        if (!strncmp(b,"L\t",2)){load_preferences(b+2);continue;}
        if (!strncmp(b,"Z\t",2)){
            int a,bstyle;
            if(sscanf(b+2,"%d%d",&a,&bstyle)==2 && (unsigned)a<STYLE_COUNT && (unsigned)bstyle<STYLE_COUNT){
                saver_style[SLEEP_PAPER]=a;
                saver_style[BOOT_PAPER]=bstyle;
            }
            continue;
        }
        if (!strncmp(b,"B\t",2)) { keypad_load(b+2); continue; }
        if (!strncmp(b,"I\t",2)){load_motion(b+2);continue;}
        if (!strncmp(b,"P\t",2)){profile_load(b+2);continue;}
        if (!strncmp(b,"M\t",2)){int n=atoi(b+2);missed=(unsigned)n<=999?n:0;continue;}
        if (!strncmp(b,"K\t",2)){menu_sound=b[2]=='1';continue;}
        if (!strncmp(b, "Q\t", 2)) {
            int digit, index;
            if (sscanf(b+2, "%d%d", &digit, &index)==2 && digit>=1 && digit<=9 && index>0 && index<=64)
                speed_contact[digit-1]=index;
            continue;
        }
        if (!strncmp(b, "S\t", 2)) {
            int t, l, g;
            if (sscanf(b + 2, "%d%d%d", &t, &l, &g) == 3 && t >= 0 && t <= 4 && l >= 10 &&
                l <= 100 && (g == 0 || g == 1)) {
                theme = t;
                brightness = l;
                grid = g;
            }
        } else if (!strncmp(b, "A\t", 2))
            alert_load(b + 2);
        else if (!strncmp(b, "H\t", 2) && nlog < 48) {
            struct log_entry row = {0};
            if (sscanf(b + 2, "%d%lld %19[+0123456789]", &row.type, &row.stamp, row.num) >= 2 &&
                (unsigned)row.type < 3 && row.stamp > 0 && row.stamp < 4102444800LL)
                logbook[nlog++] = row;
        } else if (!strncmp(b, "C\t", 2) && nc < 64) {
            char *num = strchr(b + 2, '\t');
            if (!num)
                continue;
            *num++ = 0;
            if (copy_text(names[nc], sizeof names[nc], b + 2) &&
                copy_text(numbers[nc], sizeof numbers[nc], num))
                nc++;
        } else if (!strncmp(b, "N\t", 2) && nn < 24 && copy_text(notes[nn], sizeof notes[nn], b + 2)) {
            nn++;
        } else if (!strncmp(b, "D\t", 2) && nd < 24 && copy_text(drafts[nd], sizeof drafts[nd], b + 2)) {
            nd++;
        }
    }
    fclose(f);
    for (int i=0; i<9; i++) if (speed_contact[i]>nc) speed_contact[i]=0;
}
static void edit(int type) {
    replace_entry = -1;
    *prefill = 0;
    editing = type;
    mode = type == 3 ? 4 : default_mode(type == 2);
    *entry = 0;
    lastkey = -1;
    go(EDITOR);
}
#include "checklist.h"
static void finish(void) {
    if(editing==9 && reply_fd>=0){
        if(real && physical_key && client_fd>=0 && client_id==0 && client_mode=='T')
            go(CLIENT_FILE);
        return;
    }
    if (!entry[0]) {
        if(editing==10)return;
        back();
        return;
    }
    if (editing == EDIT_TODO) { todo_finish(); return; }
    if (editing == 5) {
        if (!physical_key || !real) return;
        if (strlen(entry)<8 || strlen(entry)>63) { info(tr("Пароль от 8 до 63 байт")); return; }
        back();
        wifi_join_new();
        return;
    }
    if (editing == 8) {
        if (!physical_key || !real) return;
        if (strlen(entry)>8 || strspn(entry,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")!=strlen(entry)) {
            info(tr("До 8 знаков: латиница или цифры"));return;
        }
        int ok=vnc_begin(entry);
        explicit_bzero(entry,sizeof entry);
        back();
        if(!ok)info(tr("Ошибка запуска VNC"));
        return;
    }
    if (editing==9||editing==10) {
        if(!physical_key||!real)return;
        if(client_fd>=0)client_request(editing==10?'i':client_mode=='M'?'q':'s',entry);
        explicit_bzero(entry,sizeof entry);
        back();
        return;
    }
    if (editing == 7) {
        back();
        chrome_send('T',entry);
        explicit_bzero(entry,sizeof entry);
        return;
    }
    if (editing == 4) {
        back();
        visit(entry, 1);
        return;
    }
    if (editing == 2) {
        if (nc == 64 && replace_entry < 0) {
            info(tr("Память заполнена"));
            return;
        }
        if (!copy_text(tmpname, sizeof tmpname, entry)) {
            info(tr("Слишком длинное имя"));
            return;
        }
        if (!*number) {
            editing = 3;
            *entry = 0;
            if (replace_entry >= 0)
                copy_text(entry, sizeof entry, numbers[replace_entry]);
            mode = 4;
            lastkey = -1;
            return;
        }
    }
    if (editing >= 2) {
        int binding = depth && stack[depth-1][0] == SPEED_PICK;
        if (binding && !voice_number(entry)) {
            info(tr("Нужно от 3 до 15 цифр. С + от 7"));
            return;
        }
        int pos = replace_entry < 0 ? nc : replace_entry;
        if (pos >= 64 || !copy_text(numbers[pos], sizeof numbers[pos], editing == 2 ? number : entry)) {
            info(tr("Номер не помещается"));
            return;
        }
        copy_text(names[pos], sizeof names[pos], tmpname);
        if (replace_entry < 0) nc++;
        back();
        if (page == NUMBER)
            home();
        if (binding) {
            speed_contact[speed_index] = pos+1;
            back();
        }
        info(binding ? tr("Клавиша назначена") : tr("Контакт сохранён"));
    } else {
        int *n = editing ? &nn : &nd;
        if (*n >= 24 && replace_entry < 0) {
            info(tr("Память заполнена"));
            return;
        }
        int pos = replace_entry < 0 ? (*n)++ : replace_entry;
        if (editing) copy_text(notes[pos], sizeof notes[pos], entry);
        else copy_text(drafts[pos], sizeof drafts[pos], entry);
        back();
        info(editing ? tr("Заметка сохранена") : tr("Сохранено в черновиках."));
    }
    save();
}
static void erase(char *s) {
    int n = strlen(s);
    if (!n)
        return;
    do
        n--;
    while (n && ((s[n] & 192) == 128));
    s[n] = 0;
}
static void tapkey(int d) {
    static const char *map[][10] = {
        {" 0", "./:-_?!@1", "абвг2", "деёжз3", "ийкл4", "мноп5", "рсту6", "фхцч7", "шщъы8",
         "ьэюя9"},
        {" 0", "./:-_?!@1", "АБВГ2", "ДЕЁЖЗ3", "ИЙКЛ4", "МНОП5", "РСТУ6", "ФХЦЧ7", "ШЩЪЫ8",
         "ЬЭЮЯ9"},
        {" 0", "./:-_?!@1", "abc2", "def3", "ghi4", "jkl5", "mno6", "pqrs7", "tuv8", "wxyz9"},
        {" 0", "./:-_?!@1", "ABC2", "DEF3", "GHI4", "JKL5", "MNO6", "PQRS7", "TUV8", "WXYZ9"},
        {0},
        {" 0", "./:-_?!@1", "абвгґ2", "деєжз3", "иіїйкл4", "мноп5", "рсту6", "фхцч7", "шщь8", "юя'9"},
        {" 0", "./:-_?!@1", "АБВГҐ2", "ДЕЄЖЗ3", "ИІЇЙКЛ4", "МНОП5", "РСТУ6", "ФХЦЧ7", "ШЩЬ8", "ЮЯ'9"}};
    char num[2] = {'0' + d, 0};
    const char *a = mode == 4 ? num : map[mode][d], *s = a;
    if (lastkey == d && tick < deadline && mode != 4) {
        erase(entry);
        tap++;
        for (int j = 0; j < tap; j++) {
            glyph(0, &s);
            if (!*s) {
                tap = 0;
                s = a;
                break;
            }
        }
    } else
        tap = 0;
    const char *p = s;
    glyph(0, &p);
    int limit = editing == 8 ? 8 : editing == 5 ? 63 : editing == 2 ? 18 : editing == 3 ? 30 : editing==4||editing==7||editing==9||editing==10 ? 399 : 108, n = 0;
    for (const char *q = entry; *q; glyph(0, &q))
        n++;
    if (n >= limit || strlen(entry) + (size_t)(p - s) >= sizeof entry ||
        (editing == 2 &&
         (width(0, entry) > 205 || strlen(entry) + (size_t)(p - s) >= sizeof tmpname))) {
        lastkey = -1;
        return;
    }
    strncat(entry, s, p - s);
    lastkey = d;
    deadline = tick + tap_ms[tap_speed];
}
#include "recorder.h"
static void sound(int kind) {
    if (!real) {
        info(tr("Только на CT07"));
        return;
    }
    if (kind == 1 && (audio_pid || fm_pid)) {
        info(tr("Остановите плеер или FM"));
        return;
    }
    int dir=prepare_recordings();
    if (dir<0) {
        info(tr("Нет доступа к записям"));
        return;
    }
    if (kind==2) {
        close(dir);
        browse(6);
        return;
    }
    if (!recording_begin(dir,time(NULL))) {
        info(tr("Нет места для записи"));
        return;
    }
    tone_stop();
    pid_t p=fork();
    if (!p) {
        if (dup2(voice.fd,STDOUT_FILENO)<0) _exit(127);
        execlp("arecord","arecord","-q","-D",capture_pcm(),"-d","30","-r","16000","-f","S16_LE","-c","1",
               "-t","raw",(char *)0);
        _exit(127);
    }
    if (p<0) {
        recording_finish(0);
        info(tr("Ошибка запуска"));
        return;
    }
    busy_audio_stop=0;
    audio_pid=p;
    job=kind;
    go(AUDIO);
}
static void queue_clear(void);
static void queue_capture(void);
static int next_song(int, int);
static int play_index(int);
static int adjacent_media(int from, int direction, int wrap);
static void openfile(void);
static void stopped(int status) {
    int requested = requested_track;
    requested_track = -1;
    headset_reset();
    int ok=!status || busy_audio_stop;
    if (job==1) ok=recording_finish(ok);
    int was_player = play_fd >= 0;
    if (was_player) {
        close(play_fd);
        play_fd = -1;
    }
    audio_pid=0;
    if (was_player && !progress.video) {
        if (!status && !busy_audio_stop && player_ready)
            requested = next_song(1, 1);
        if (requested >= 0 && !phone_state && !call_pending && !alerting && play_index(requested))
            return;
        queue_clear();
        winamp = 0;
    }
    if (page==AUDIO) {
        back();
        if (was_player && progress.video && page == FILES && !phone_state && !call_pending && !alerting) {
            if (!status && !busy_audio_stop && player_ready)
                requested = adjacent_media(sel, 1, 0);
            if (requested >= 0) {
                job = 0;
                sel = requested;
                openfile();
                return;
            }
        }
        if (!ok && was_player)
            info(WIFEXITED(status) && WEXITSTATUS(status) == 3 ? tr("Ошибка вывода звука") :
                 WIFEXITED(status) && WEXITSTATUS(status) == 4 ? tr("Ошибка плеера") :
                 tr("Формат не поддержан"));
        else if (!ok) info(tr("Ошибка аудио"));
        else if (job==1) info(access("/run/internal-ready",F_OK) ?
                              tr("Запись сохранена") : tr("Сохранено в E:/Recordings"));
    }
    job=0;
}
// A newly selected song replaces the previous one without changing browser state.
static void stop_song(void) {
    if (!music_active() || audio_pid <= 0) return;
    busy_audio_stop = 1;
    requested_track = -1;
    kill(audio_pid, SIGINT);
    while (waitpid(audio_pid, NULL, 0) < 0 && errno == EINTR) {}
    stopped(0);
}
static void play_file(int fd, const char *name, int mp3, int video, int wav, int use_amp) {
    if (fm_pid) {
        info(tr("Сначала выключите FM"));
        return;
    }
    stop_song();
    tone_stop();
    if (audio_pid) {
        info(tr("Аудио занято"));
        return;
    }
    pid_t p;
    if (!access(CT07_PLAYER, X_OK)) {
        if (!video) queue_capture();
        p = player_start(fd, name, video);
        if (p < 0 && !video) queue_clear();
    } else if (mp3 || wav) {
        // Rescue boot and installations without the optional decoder.
        p = fork();
        if (!p) {
            char gain[2] = {'0' + level, 0};
            dup2(fd, 0);
            if (mp3)
                execl("/usr/bin/chime", "chime", gain, "-", (char *)0);
            else
                execlp("aplay", "aplay", "-q", (char *)0);
            _exit(127);
        }
    } else {
        info(tr("Установите плеер"));
        return;
    }
    if (p < 0) {
        info(tr("Ошибка запуска"));
        return;
    }
    winamp = use_amp && !video && play_fd >= 0;
    audio_pid = p;
    job = 3;
    busy_audio_stop = 0;
    go(AUDIO);
}
#include "ctapp-run.h"
static const char *shot_path(void);
#include "extras.h"
#include "screenshot.h"
#include "chrome-input.h"
#include "file-actions.h"
#include "install-app.h"
#include "set-wallpaper.h"
#include "client-files.h"
#include "client-ui.h"
#include "playlist.h"
#include "sms-ui.h"
static void extras_render(void) {
    if (page == FILES)
        drawfiles();
    else if (page == FILE_DELETE)
        file_delete_screen();
    else if (page == READER)
        reader();
    else if (page == IMAGE || have_frame) {
        picture();
        if (page == JAVA && android_app) mouse_draw();
    } else
        center(120, 144, 2, WHITE, android_app == 2 ? tr("Запуск notPipe…") :
               android_app ? tr("Запуск Android…") : mre_app ? tr("Запуск MRE…") : tr("Запуск Java…"));
}
#include "actions.h"
#include "usb.h"
#include "contacts-vcf.h"
#include "update-ui.h"
#include "regional-settings.h"
static void pick_speed(int index) {
    speed_index = index;
    go(SPEED_PICK);
    if (speed_contact[index]) sel=speed_contact[index]-1;
}
static void show_mail(int index) {
    char *body = mail_body(&inbox[index]);
    if (!body) {
        back();
        info(tr("SMS не найдено"));
        return;
    }
    opened_mail = index;
    copy_text(mail_from, sizeof mail_from, inbox[index].from);
    reader_sms = 1;
    hist = nr = nu = 0;
    lines(mail_from, -1);
    lines(inbox[index].stamp, -1);
    char *rest = body, *line;
    while ((line = strsep(&rest, "\n")))
        lines(line, -1);
    free(body);
    if (sel >= nr) sel = nr ? nr - 1 : 0;
}
// A late segment may move this message to the top. Anchor the cursor to
// a file that was already displayed, never to the previous list position.
static void refresh_mail(void) {
    int reading = page == READER && reader_sms;
    if (page != INBOX && !reading) return;
    int index = reading ? opened_mail : sel;
    char anchor[27] = "";
    unsigned part = 0;
    if (index < mailcount) {
        struct mail_group *g = &inbox[index];
        while (part < g->total && !*g->file[part]) part++;
        if (part < g->total) copy_text(anchor, sizeof anchor, g->file[part]);
    }
    mail_list();
    for (int i = 0; *anchor && i < mailcount; i++) {
        if (part >= inbox[i].total || strcmp(inbox[i].file[part], anchor)) continue;
        if (!reading) sel = i;
        else {
            if (depth) stack[depth - 1][1] = i;
            show_mail(i);
        }
        return;
    }
    if (reading) back();
    sel = 0;
}
static void open_inbox(int from_notice) {
    mail_list();
    go(INBOX);
    if (from_notice) {
        for (int i = 0; i < mailcount; i++) {
            if (!mail_contains(&inbox[i], sms_notice.anchor)) continue;
            sel = i;
            go(READER);
            show_mail(i);
            break;
        }
    }
    if (real) unlink(INBOX_PATH "/.unread");
    unread = 0;
    memset(&sms_notice, 0, sizeof sms_notice);
}
static void selectitem(void) {
    if (screens[page].select) {
        screens[page].select();
        return;
    }
    switch (page) {
    case MENU:
        if (SE && se_items[sel] == FILES)
            browse(0);
        else
            go(SE ? se_items[sel] : MSG + sel);
        break;
    case QUICK:
        if(sel==10)task_open();
        else if (sel == 11)
            torch_toggle();
        else if (sel == 3)
            sound(1);
        else
            go((int[]){LOCK, CALC, CALENDAR, AUDIO, LIGHT, POWER_MENU, SOUNDS, ALARM_SET,
                       TIMER_SET, SIM_MENU}[sel]);
        break;
    case INBOX:
        if (sel < mailcount) {
            int index = sel;
            go(READER);
            show_mail(index);
        }
        break;
    case STK_MENU:
        if (stk_kind == 33) {
            info(stk_title);
            break;
        }
        if (sel < stk_count)
            go(STK_CONFIRM);
        break;
    case SIM_NETWORK:
        if(!rat_pid)rat_start(sel==1?2:sel==2?6:0,0);
        break;
    case SIM_MENU:
        if (sel < 2)
            slot_info(sel + 1);
        else if (sel == 2) {
            copy_text(number, sizeof number, "*105#");
            go(USSD_CHECK);
        } else if (sel == 3) {
            *number = 0;
            go(NUMBER);
        } else if (sel == 4)
            go(MOBILE);
        else if (sel==6)go(SIM_NETWORK);
        else if (load_stk())
            go(STK_MENU);
        else
            info(tr("SIM не передала\nменю оператора"));
        break;
    case MSG:
        if (sel == 2)
            open_inbox(0);
        else if (sel)
            go(DRAFTS);
        else
            edit(0);
        break;
    case SPEED_KEYS:
        pick_speed(sel);
        break;
    case SPEED_PICK:
        if (nc < 64 && sel == nc + !!speed_contact[speed_index]) {
            *number = 0;
            edit(2);
            break;
        }
        if (sel<nc && !voice_number(numbers[sel])) {
            info(tr("Нужно от 3 до 15 цифр. С + от 7"));
            break;
        }
        speed_contact[speed_index] = sel<nc ? sel+1 : 0;
        save();
        back();
        info(speed_contact[speed_index] ? tr("Клавиша назначена") : tr("Назначение снято"));
        break;
    case BOOK:
        if (!sel) {
            number[0] = 0;
            edit(2);
        } else {
            chosen = sel - 1;
            go(CARD);
        }
        break;
    case LOG:
        log_type = sel;
        if(!sel && missed){missed=0;save();}
        go(HISTORY);
        break;
    case HISTORY: {
        const char *num = logbook[log_index[sel]].num;
        if (!*num)
            info(tr("Номер скрыт"));
        else {
            copy_text(number, sizeof number, num);
            go(NUMBER);
        }
        break;
    }
    case MAIL_ACTION:
    case ENTRY_ACTION:
    case CONTACT_ACTION:
        if(page==MAIL_ACTION && sel==4){
            char *body=mail_body(&inbox[opened_mail]);
            back();clip_copy(body);free(body);
        }else if(page==ENTRY_ACTION && sel==2){
            back();clip_copy(viewtype?notes[chosen]:drafts[chosen]);
        }else if(page==CONTACT_ACTION && sel==3){
            back();clip_copy(numbers[chosen]);
        }else record_action();
        break;
    case VNC_PANEL:
        if(sel==3){
            if(vnc_wifi)info(vnc_endpoint());
            else info(tr("На ПК: adb forward\ntcp:5900 tcp:5900\nVNC: 127.0.0.1\nПорт 5900"));
        }
        else if (!real || !physical_key) break;
        else if(sel==4){vnc_stop();vnc_wifi=!vnc_wifi;sel=0;}
        else if(sel==2) vnc_stop();
        else if(vnc_wifi && !wlan_address(vnc_addr)) info(tr("Подключитесь к Wi-Fi"));
        else if(!vnc_wifi && readnum("/run/usb-mode",0)!=4) info(tr("Выберите режим ADB"));
        else if(sel==0){edit(8);mode=2;}
        else if(!vnc_begin(""))info(tr("Ошибка запуска VNC"));
        break;
    case DEVELOPERS:
        if(sel==2){go(MULTITOOL);tool_open(TOOL_WIFI);}
        else go(sel==1?VNC_PANEL:SHELL_CONFIRM);
        break;
    case SETTINGS:
        if(sel==count-1)go(DEVELOPERS);
        else if(sel>=16)go(sel==16 && DEVICE_OTA?UPDATES:TRANSFER);
        else if(sel==13){go(UI_LANGUAGE);sel=ui_language;}
        else if(sel==14)go(DATE_TIME);
        else if(sel==15)go(KEYBOARD_PREFS);
        else if (sel == 7)
            storage_info();
        else if (sel == 11) {
            wifi_list();
            go(WIFI_PANEL);
            wifi_scan();
        } else if (sel == 12) {
            go(BLUETOOTH);
            bt_poll();
        } else
            go((int[]){THEME, LIGHT, OPTIONS, LOCK, USB_PANEL, SOUNDS, DISPLAY, 0, POWER_MENU, SIM_MENU, ABOUT}[sel]);
        break;
    case SOUNDS:
        if (sel == 0) {
            go(PROFILES);
            sel = profile;
        } else if (sel == 1) {
            go(RING_LIST);
            sel = ringtone;
        } else if (sel == 2) {
            go(SMS_LIST);
            sel = sms_tone;
        } else if (sel == 3)
            go(VOLUME);
        else if (sel == 4) {
            if(profile_muted()){info(tr("Вибрация задана профилем"));break;}
            vibration = !vibration;
            save();
            if (vibration)
                vibrate(150);
        } else if (sel==6)toggle_menu_sound();
        else { import_sms = 0; browse(4); }
        break;
    case PROFILES:
        tone_stop();profile_set(sel);
        save();
        back();
        break;
    case RING_LIST:
    case SMS_LIST:
        tone_stop();
        if (sel == count - 1) {
            import_sms = page == SMS_LIST;
            browse(4);
            break;
        }
        if (page == RING_LIST)
            ringtone = sel;
        else
            sms_tone = sel;
        save();
        back();
        break;
    case DISPLAY:
        if (sel == 0) {
            screen_time = screen_time == 15   ? 30
                          : screen_time == 30 ? 45
                          : screen_time == 45 ? 60
                          : screen_time == 60 ? 120
                                              : 15;
            save();
        } else if (sel == 1) {
            lock_seconds = lock_seconds == 0    ? 30
                           : lock_seconds == 30 ? 60
                           : lock_seconds == 60 ? 120
                                                : 0;
            save();
        } else if(sel==4){
            go(ICON_MODES);sel=icon_mode;
        } else if (sel == 5) {
            go(KEYPAD_LIGHT);
            sel = keypad_mode;
        } else if (sel==6 || sel==7) {
            go(sel==6 ? SLEEP_STYLE : INTRO_STYLE);
            sel=saver_style[style_target()];
        } else
            go(sel == 2 ? PHOTO : LIGHT);
        break;
    case GALLERY:
        if (sel < 2)
            browse(!sel);
        else if (sel == 2)
            go(PHOTO);
        else if (sel == 3)
            sound(2);
        else if (sel == 5)
            browse(8);
        else if (sel == 6)
            browse(15);
        else
            go(CAMERA);
        break;
    case MEDIA:
        if (sel == 7 || (sel == 2 && music_active())) {
            if (music_active()) {
                winamp = sel == 7;
                go(AUDIO);
            } else go(WINAMP);
        } else if (sel == 6) {
            stop_song();
            go(FM_PANEL);
            fm_failed = fm_menu = 0;
            if(wired_headphones && fm_fd < 0)fm_start(!fm_n);
        } else if (sel < 2)
            sound(sel + 1);
        else if (sel == 2 || sel == 5)
            browse(sel == 2 ? 3 : 8);
        else
            go(sel == 3 ? SOUNDS : GALLERY);
        break;
    case ORG:
        if (sel == 8) {
            if (todo_read()) go(TODO_LIST);
            else info(tr("Не удалось открыть список"));
        } else if (sel == 7)
            torch_toggle();
        else
            go((int[]){CALENDAR, NOTEBOOK, CALC, WATCH, ALARM_SET, TIMER_SET, GPS_PANEL}[sel]);
        break;
    case APPS:
        if (sel == 9)
            browse(7);
        else if (sel == 10)
            go(APP_LIBRARY);
        else if(sel==11){
            if(real && physical_key)launch_vm(1);
        } else if (sel == 4 || sel == 5)
            browse(sel == 4 ? 2 : 0);
        else
            go((int[]){CALC, WATCH, NOTEBOOK, ABOUT, 0, 0, CAMERA, RADIO, GALLERY}[sel]);
        break;
    case APP_LIBRARY:
        if(sel==count-1)go(APP_CATALOG);
        else if(sel==count-2)browse(11);
        else if(sel==count-3)browse(2);
        else if(real && physical_key){
            int id=pkg_rows[sel];
            if(!pkg_installed(id))info(tr("Приложение недоступно"));
#ifdef CTAPP_BUNDLE
            else if (id>=SAMPLE_ID) {
                int fd=cta_sample_fd(id-SAMPLE_ID);
                if (fd<0) info(tr("Ошибка запуска"));
                else { cta_open(fd); close(fd); }
            }
#endif
            else if(id!=PIPE_ID)client_start(id);
            else if(audio_pid)info(tr("Остановите музыку"));
            else launch_vm(2);
        }
        break;
    case APP_CATALOG:
        if(sel==count-1)browse(13);
        else if(real && physical_key){
            int id=pkg_rows[sel];
            if(!pkg_install(id))info(tr("Ошибка установки"));
            else{
                back();items();
                for(int i=0;i<count-3;i++)if(pkg_rows[i]==id)sel=i;
                info(tr("Установлено"));
            }
        }
        break;
    case APP_REMOVE:
        if(sel)back();
        else if(real && physical_key){
            int ok=pkg_installed(pkg_selected) && pkg_remove(pkg_selected);
            back();
            info(ok?tr("Удалено\nДанные сохранены"):tr("Не удалось удалить"));
        }
        break;
    case VPN_SERVERS: {
        if(!physical_key || !real || vpn_pid)break;
        char op[32];
        snprintf(op,sizeof op,"pick:%d",sel);
        back();
        vpn_start(op,NULL,0);
        break;
    }
    case HAPP:
        if(sel==7)info(tr("QR, буфер или файл\nE:/Downloads/Happ.txt\nСсылка HTTPS или VLESS.\nИмпорт заменит профиль."));
        else if(!real || !physical_key || vpn_importing || vpn_stopping)break;
        else if(sel==6){clip_clear();info(tr("Буфер очищен"));}
        else if(sel && vpn_pid)info(tr("Отключите VPN"));
        else if(sel==1){
            vpn_list();
            if(!vpn_count)info(tr("Сначала импортируйте подписку или VLESS"));
            else{go(VPN_SERVERS);sel=vpn_selected;}
        } else if(sel==2){
            video_mode=0;
            if(camera_begin(0))go(VIEWFINDER);
            else info(tr("Камера занята"));
        } else if(sel==3){
            if(!*clipboard)info(tr("Буфер пуст"));
            else vpn_start("paste",clipboard,strlen(clipboard));
        } else if(sel==4)vpn_start("import",NULL,0);
        else if(sel==5)vpn_start("refresh",NULL,0);
        else if(vpn_pid){vpn_stopping=1;kill(vpn_pid,SIGTERM);}
        else vpn_start("run",NULL,0);
        break;
    case NET:
        if (sel == 5)
            go(HAPP);
        else if (sel == 2)
            go(BROWSER);
        else if (sel == 3)
            go(RADIO);
        else if (sel == 4)
            go(MOBILE);
        else if (sel == 1)
            wifi_details();
        else {
            wifi_list();
            go(WIFI_PANEL);
            wifi_scan();
        }
        break;
    case POWER_MENU:
        go(sel ? RESTART : POWER_OFF);
        break;
    case USB_PANEL:
        usb_select();
        break;
    case WIFI_PANEL:
        wifi_action(sel);
        break;
    case BROWSER:
        hist = 0;
        if (sel == 6) {
            if(audio_pid) info(tr("Остановите музыку"));
            else if(real && physical_key) launch_vm(2);
        } else if (sel == 5) {
            if (access(CHROME_DIR "/chrome",X_OK)) info(tr("Chromium не установлен"));
            else chrome_text=!chrome_text;
        } else if (sel == 4)
            browse(9);
        else if (!sel || sel == 3) {
            address();
            web_search = stack[depth-1][1] == 3;
        } else
            visit(sel == 1 ? "https://ru.wikipedia.org/" : "https://news.ycombinator.com/", 1);
        break;
    case CAMERA:
        video_mode = sel >= 2;
        if (!real || camera_begin(sel & 1))
            go(VIEWFINDER);
        else
            info(tr("Камера занята"));
        break;
    case RADIO:
        if (sel < 2)
            slot_info(sel + 1);
        else if (sel == 2) {
            wifi_list();
            go(WIFI_PANEL);
            wifi_scan();
        } else if (sel == 3) {
            go(BLUETOOTH);
            bt_poll();
        } else if (sel == 4)
            go(MOBILE);
        else if (sel == 5)
            go(SIM_MENU);
        else if (sel == 7)
            go(USB_PANEL);
        else if (sel == 8)
            go(GPS_PANEL);
        else {
            cellular();
            char detail[240];
            snprintf(detail, sizeof detail, tr("Модем MD1  %d\n%s\nCSQ %d   REG %d\n%s\nCSQ %d   REG %d"),
                     live_md(), slots[0].label, slots[0].csq, slots[0].reg,
                     slots[1].label, slots[1].csq, slots[1].reg);
            info(detail);
        }
        break;
    case PHOTO:
        if(sel==5){pick_paper(DESKTOP_PAPER);break;}
        background = sel == 4 ? -1 : sel;
        wallpaper();
        save();
        back();
        break;
    case THEME:
        if (sel >= 4 && (sel > 4 || !real || access(NTH_FILE,R_OK))) {
            int index=sel-4-(!access(NTH_FILE,R_OK));
            if (index >= 0 && index < nth_count) {
                int fd=nth_open(index);
                if (fd<0) info(tr("Тема недоступна"));
                else {import_nth(fd); close(fd);}
            } else browse(5);
            break;
        }
        theme = sel;
        background = -1;
        grid = 1;
        wallpaper();
        save();
        back();
        for (int i = 0; i < depth; i++)
            if (stack[i][0] == MENU)
                stack[i][1] = 0;
        break;
    case OPTIONS:
        grid = sel;
        save();
        back();
        break;
    case NOTEBOOK:
        if (!sel) {
            edit(1);
            break;
        }
        chosen = sel - 1;
        viewtype = 1;
        go(VIEW);
        break;
    case DRAFTS:
        chosen = sel;
        viewtype = 0;
        go(VIEW);
        break;
    }
}
static void calculate(char key) {
    if (key == 'l') {
        copy_text(calc, sizeof calc, "0");
        op = 0;
        fresh = 1;
        return;
    }
    if (key >= '0' && key <= '9') {
        if (fresh || !strcmp(calc, "0"))
            *calc = 0;
        fresh = 0;
        int n = strlen(calc);
        if (n < 11) {
            calc[n] = key;
            calc[n + 1] = 0;
        }
        return;
    }
    if (key == '*') {
        if (fresh)
            copy_text(calc, sizeof calc, "0");
        fresh = 0;
        if (!strchr(calc, '.') && strlen(calc) < 11)
            strcat(calc, ".");
        return;
    }
    double v = strtod(calc, NULL);
    if (key == '#') {
        snprintf(calc, sizeof calc, "%.9g", -v);
        fresh = 0;
        return;
    }
    char next = key == 'U' ? '+' : key == 'D' ? '-' : key == 'L' ? '*' : key == 'R' ? '/' : 0;
    if (op && !fresh) {
        if (op == '/' && v == 0) {
            calculate('l');
            info(tr("Деление на ноль"));
            return;
        }
        v = op == '+' ? acc + v : op == '-' ? acc - v : op == '*' ? acc * v : acc / v;
    }
    snprintf(calc, sizeof calc, "%.9g", v);
    fresh = 1;
    acc = v;
    op = next;
}
#include "fm-keys.h"
#include "alerts-keys.h"
#include "telephone-keys.h"
#include "bluetooth-keys.h"
#include "shell.h"
#include "functions.h"
static int show_functions(void){
    return !symbol_page && panel_owner!=page && app_has_menu();
}
#include "menu-click.h"
#include "tasks.h"
static void viewfinder_key(char k) {
    int ok = k == 'o' || k == 'g';
    if (k == 'r' || k == 'e') {
        cam_switching = 0;
        camera_end();
        if (k == 'e') home();
        else back();
    } else if(qr_mode()){
        if(physical_key && real && cam_seq && (ok || k=='5')){
            back();
            vpn_start("qr",still,640*480);
            camera_end();
        }
    } else if (k == '0' && !movie.f && !cam_switching) {
        video_mode = !video_mode;
    } else if (k == 'l' && !movie.f && !cam_switching) {
        if (real) {
            cam_switching = 1;
            camera_end();
        } else cam_front = !cam_front;
    } else if (physical_key && real && (ok || k == '5')) {
        if (movie.f) movie_stop();
        else if (video_mode) movie_start();
        else shutter();
    }
}

static int key_direction(char k) {
    return (k == 'D' || k == 'R') - (k == 'U' || k == 'L');
}
static void adb_press(char k) { adb_key(k, key_direction(k)); }
static void bt_press(char k) { bt_input(k, key_direction(k)); }
static void volume_press_key(char k) { volume_key(k, key_direction(k)); }
static void clock_press(char k) { clock_key(k, k >= '0' && k <= '9' ? k - '0' : -1); }

static void keypad_items(void) {
    title = tr("Подсветка клавиш");
    for (int i = 0; i < KEYPAD_CHOICES; i++) labels[count++] = tr(keypad_labels[i]);
}
static void keypad_select(void) {
    keypad_mode = sel;
    if (physical_key || keypad_due) keypad_touch();
    save();
    back();
}
static void motion_items(void) {
    for (int i = 0; i < MOTION_COUNT; i++) labels[count++] = tr(motion_names[i]);
}
static void motion_select(void) {
    icon_mode = sel;
    save();
    back();
}

static const struct screen_ops screens[PAGE_COUNT] = {
    [UI_LANGUAGE] = {.items=language_items,.select=language_select},
    [INPUT_LANGUAGE] = {.items=language_items,.select=language_select},
    [KEYBOARD_PREFS] = {.items=keyboard_items,.select=keyboard_select},
    [KEY_DELAY] = {.items=keyboard_choice_items,.select=keyboard_choice_select},
    [KEY_LOCK_DELAY] = {.items=keyboard_choice_items,.select=keyboard_choice_select},
    [DATE_TIME] = {.items=date_items,.select=date_select},
    [TIME_EDIT] = {date_screen,date_key},
    [DATE_EDIT] = {date_screen,date_key},
    [TASKS] = {.items = task_list, .select = system_select},
    [UPDATES] = {.items = update_items, .select = system_select},
    [TRANSFER] = {.items = transfer_items, .select = system_select},
    [KEYPAD_LIGHT] = {.items = keypad_items, .select = keypad_select},
    [ICON_MODES] = {.items = motion_items, .select = motion_select},
    [ABOUT] = {sym_about, system_key},
    [UPDATE_CONFIRM] = {update_view, system_key},
    [UPDATE_PROGRESS] = {update_view, system_key},
    [TRANSFER_CONFIRM] = {transfer_screen, system_key},
    [TODO_LIST] = {todo_screen, todo_key},
    [TODO_DELETE] = {todo_screen, todo_key},
    [TODO_CLEAR] = {todo_screen, todo_key},
    [SHELL] = {shell_screen, shell_key},
    [SHELL_CONFIRM] = {shell_screen, shell_key},
    [MULTITOOL] = {tool_screen, tool_key},
    [CLIENTS] = {client_screen, client_key},
    [CLIENT_FILE] = {client_confirm_screen, client_confirm_key},
    [CHROMIUM] = {chrome_screen, client_browser_key},
    [CHROME_CONFIRM] = {chrome_screen, client_browser_key},
    [DEVICE_ID] = {identity_screen, identity_key},
    [ADB_TRUST] = {adb_screen, adb_press},
    [ADB_FORGET] = {adb_screen, adb_press},
    [BLUETOOTH] = {bt_panel, bt_press},
    [BT_PAIR] = {bt_panel, bt_press},
    [VOLUME] = {volume_screen, volume_press_key},
    [TIMER_SET] = {clock_screen, clock_press},
    [ALARM_SET] = {clock_screen, clock_press},
    [WINAMP] = {amp_screen, amp_key},
    [FM_PANEL] = {fm_screen, fm_key},
    [GPS_PANEL] = {gps_screen, gps_key},
    [VIEWFINDER] = {viewfinder, viewfinder_key},
    [SLEEP_STYLE] = {.items=style_items,.select=style_select},
    [INTRO_STYLE] = {.items=style_items,.select=style_select},
    [STYLE_PREVIEW] = {preview_screen,preview_key},
    [WALL_WAIT] = {wall_wait_screen, wall_wait_key},
};

static int automatic_lock;
static int lock_if_idle(void) {
    if ((page==BLUETOOTH && (bt_job||bt_confirm||bt_pair||bt_visible)) || !lock_seconds || phone_state || alerting || page == LOCK ||
        tick - last_input < lock_seconds * 1000 || cam_pid || (jpid&&!java_paused) || worker || usb_worker ||
        (audio_pid && !music_active()) || call_pending || gps_pid || gps_retry_at || page == VIEWFINDER || page == JAVA || page == AUDIO || page == FM_PANEL ||
        page == SMS_WAIT || page == USSD_WAIT || page == ADB_TRUST || page == BT_PAIR ||
        page == DEVICE_ID || page == STK_MENU || (page == WATCH && started))
        return 0;
    if(page==EDITOR && (editing>=9 || (editing==7 && client_mode=='B'))){explicit_bzero(entry,sizeof entry);back();}
    if(client_mode=='B' && (page==CHROME_CONFIRM||page==CHROMIUM)){chrome_close();back();}
    if(page==CLIENTS){client_close();back();}
    if (page == SHELL) { shell_close(); back(); }
    if (page == CT_APP) { cta_close(); back(); }
    if (chrome_fd>=0 && !chrome_paused) {
        if(page==EDITOR && depth && stack[depth-1][0]==CHROMIUM) back();
        chrome_close();
        if(page==CHROMIUM) back();
    }
    go(LOCK);
    automatic_lock = 1;
    unlock = 0;
    return 1;
}
static void press(char k) {
    if (sleeping && k != 'e' && !phone_state && !alerting)
        return;
    last_input = tick;
    pulse = tick;
    booting = 0;
    if (sleeping) {
        sleeping = dim = 0;
        led(brightness);
        return;
    }
    if (page == EDITOR && (editing == 5 || editing==8) && k == 'e') explicit_bzero(entry,sizeof entry);
    if (phone_state) {
        call_keys(k);
        return;
    }
    if (alerting && page != SMS_WAIT) {
        if (strchr("loerg", k)) {
            if (k == 'l') {
                if (alerting == 1)
                    alarm_again = tick + 300000;
                else
                    timer_end = tick + 300000;
            }
            alerting = 0;
            tone_stop();
            vibrate(0);
        }
        return;
    }
    if (page == CT_APP) { cta_key(k); return; }
    if(chrome_click_due && k!='o'){
        if(page==CHROMIUM && strchr("UDLR2468",k))chrome_key('5');
        chrome_click_due=0;
    }
    if(client_private() && !physical_key && k!='e')return;
    if(page==ICON_MODES && k=='l')return; // press() has already restarted the preview.
    if(panel_key(&k))return;
    if (screens[page].press) {
        screens[page].press(k);
        return;
    }
    if (k == '#' && (page == BOOK || page == MSG || page == NOTEBOOK)) {
        sel = 0;
        selectitem();
        return;
    }
    int d = k >= '0' && k <= '9' ? k - '0' : -1;
    int ok = k == 'o' || k == 'g';
    int delta = key_direction(k);
    if (page == FILE_DELETE) {
        if (k == 'r') back();
        else if (k == 'e') home();
        else if (delta) sel = (sel + delete_count + delta) % delete_count;
        else if (k == 'o' && physical_key && real) finish_file_delete();
        return;
    }
    if (page == REMOVE || page == PICK_RING) {
        if (k == 'r')
            back();
        else if (k == 'e')
            home();
        else if (k == 'o' && physical_key && real) {
            if (page == REMOVE)
                remove_record();
            else
                set_mp3();
        }
        return;
    }
    if (page == RING_LIST || page == SMS_LIST) {
        items();
        if (k == 'l') {
            if (sel != count - 1) tone(sel + (sel == 3 && page == SMS_LIST), 1);
            return;
        }
        if (k == 'r' || k == 'e' || delta)
            tone_stop();
    }
    if (page == STK_MENU && (k == 'r' || k == 'e') && (stk_kind == 36 || stk_kind == 33)) {
        operate('t', "-1");
    }
    if (page == STK_CONFIRM) {
        if (k == 'e')
            home();
        else if (k == 'r')
            back();
        else if (k == 'o' && physical_key && real) {
            back();
            struct stat st;
            if (stat("/run/toolkit", &st) || st.st_ino != stk_inode || sel >= stk_count ||
                !operate('t', stk_ids[sel]))
                info(tr("Команда недоступна"));
        }
        return;
    }
    if (page == USSD_CHECK || page == USSD_WAIT) {
        if (k == 'e' || k == 'r') {
            if (page == USSD_WAIT)
                operate('c', NULL);
            if (k == 'e')
                home();
            else
                back();
        } else if (page == USSD_CHECK && ok && physical_key && real) {
            unlink("/run/ussd");
            if (operate('u', number)) {
                page = USSD_WAIT;
                ussd_limit = tick + 40000;
            } else
                info(tr("Модем недоступен"));
        }
        return;
    }
    if (page == MOBILE) {
        if (k == 'e')
            home();
        else if (k == 'r')
            back();
        else if (k == 'o' && pdp != 2 && physical_key && real) {
            if (!operate(pdp == 1 ? 'x' : 'i', NULL))
                info(tr("Модем недоступен"));
            else
                pdp = 2;
        }
        return;
    }
    if (page == DIAL_CONFIRM) {
        if (call_pending) {
            if (k == 'e' || k == 'r')
                operate('h', NULL);
            return;
        }
        if (k == 'e')
            home();
        else if (k == 'r')
            back();
        else if (k == '1' || k == '2')
            selected_sim = k - '1';
        else if (delta)
            selected_sim ^= 1;
        else if (k == 'g' && physical_key && real) {
            cellular();
            if (!slots[selected_sim].online && !emergency_number(outgoing)) {
                info(tr("Нет сотовой сети"));
                return;
            }
            if (!operate('d', outgoing)) {
                info(tr("Модем недоступен"));
                return;
            }
            call_pending = tick + 6500;
            call_type = 2;
        }
        return;
    }
    if (page == SMS_TO || page == SMS_CONFIRM || page == SMS_WAIT) {
        sms_input(k);
        return;
    }
    if (page == CARD && k == 'l') {
        go(CONTACT_ACTION);
        return;
    }
    if (page == VIEW && k == 'l') {
        go(ENTRY_ACTION);
        return;
    }
    if (page == READER && reader_sms && k == 'l') {
        go(MAIL_ACTION);
        return;
    }
    if (page == VIEW && !viewtype && ok) {
        *prefill = 0;
        sms_begin(drafts[chosen]);
        return;
    }
    if (page == JAVA) {
        if (k == 'e' && !android_app && !mre_app) {
            request_java_exit();
        } else if (k == 'e') {
            endjava();
            back();
        } else if (android_app)
            android_key(k, 0);
        else
            java_key(k, 0);
        return;
    }
    if (page == READER) {
        if (k == 'e') {
            cancelweb();
            home();
        } else
            webkey(k, ok, delta);
        return;
    }
    if (page == IMAGE) {
        if (k == 'e')
            home();
        else if (delta && nf) {
            back();
            for (int j = 0; j < nf; j++) {
                sel = (sel + nf + delta) % nf;
                if (!folder[sel] && photo(files[sel])) {
                    openfile();
                    break;
                }
            }
        } else
            back();
        return;
    }
    if (page == FILES) {
        if(kind==14 && ok && nf && !folder[sel]){wall_set(sel,pick_target);return;}
        if(kind==13 && ok && nf && !folder[sel]){install_selected();return;}
        if((kind==13 || kind==14) && k=='*')return;
        if(kind==17){
            if(k=='*')return;
            if(ok && nf && !folder[sel]){
                if(physical_key && client_fd>=0 && client_id==0 && client_mode=='T' &&
                   editing==9 && depth && stack[depth-1][0]==EDITOR)reply_pick();
                return;
            }
        }
        if(kind==16){
            if(k=='*')return;
            if(ok && nf && !folder[sel]){
                if(physical_key && client_fd>=0 && client_id==0 && client_mode=='T'){
                    client_index=sel;
                    openfile();
                    if(page==IMAGE){back();go(CLIENT_FILE);}
                }
                return;
            }
        }
        if(kind==12){
            if(k=='*')return;
            if(ok&&nf&&!folder[sel]){
                if(physical_key && client_fd>=0 && client_mode=='H'){client_index=sel;go(CLIENT_FILE);}
                return;
            }
        }
        if (k == '*' || (marked_count && ok && nf && !folder[sel])) {
            toggle_file_mark();
            return;
        }
        if (k == 'e')
            home();
        else if (k == 'r') {
            if (strlen(path) > (size_t)rootlen) {
                *strrchr(path, '/') = 0;
                scan();
            } else if (!strcmp(path, "/run/card") || !strcmp(path, "/run/internal")) {
                copy_text(path, sizeof path, files_root());
                rootlen = strlen(path);
                scan();
            } else
                back();
        } else if (ok)
            openfile();
        else if (k == 'l')
            scan();
        else if (nf)
            sel = (sel + nf + delta) % nf;
        return;
    }
    if (dim) {
        led(brightness);
        dim = 0;
    }
    if (page == LOCK) {
        if (unlock && k == '*' && tick < deadline) {
            if (automatic_lock) back();
            else home();
            unlock = automatic_lock = 0;
        } else {
            unlock = k == 'l';
            deadline = tick + 2500;
        }
        return;
    }
    if (page == AUDIO) {
        if (play_fd >= 0) {
            show_controls = tick + 3000;
            if (!progress.video && (k == 'r' || k == 'e')) {
                if (k == 'e') home(); else back();
                return;
            }
            if (!progress.video && k == '1') {
                int type = winamp ? 10 : 3;
                back();
                if (page != FILES) browse(type);
                return;
            }
            if (!progress.video && k == '2') { winamp = 1; repeat_mode = (repeat_mode + 1) % 3; return; }
            if (!progress.video && k == '3') { winamp = 1; shuffle_on ^= 1; return; }
            if (k != 's' && k != 'r' && k != 'e' && k != 'l') {
                player_control(k);
                return;
            }
            if (k != 'e') k = 'r';
            delta = 0;
        }
        if (delta && job != 1) {
            if (level + delta >= 1 && level + delta <= 5) {
                level += delta;
                if (real) media_volume(level);
                save();
            }
            return;
        }
        if (!ok && k != 'r' && k != 'e')
            return;
        requested_track = -1;
        busy_audio_stop = 1;
        if (audio_pid > 0)
            kill(audio_pid, SIGINT);
        if (k == 'e')
            home();
        return;
    }
    if (k == 'e') {
        home();
        return;
    }
    if (page == HOME) {
        if(!sms_visible() && missed && strchr("olr",k)){
            missed=0;save();if(k!='r'){log_type=0;go(HISTORY);}return;
        }
        if (sms_visible() && (k == 'o'  || k == 'l' || k == 'r')) {
            if (k == 'r') sms_notice.hidden = 1;
            else open_inbox(k == 'o');
            return;
        }
        if (k == 'o')
            go(MENU);
        else if (k == 'l')
            go(QUICK);
        else if (k == 'r' || k == 'D')
            go(BOOK);
        else if (k == 'g')
            go(LOG);
        else if (k == 'L')
            go(MSG);
        else if (k == 'U' && (music_active() || fm_fd >= 0))
            go(fm_fd >= 0 ? FM_PANEL : AUDIO);
        else if (k == 'U')
            go(CALENDAR);
        else if (k == 'R')
            go(ORG);
        else if (d >= 0 || k == '*' || k == '#') {
            number[0] = k;
            number[1] = 0;
            go(NUMBER);
        }
        return;
    }
    if (page == NUMBER) {
        if (k == 'r' && *number) {
            erase(number);
            if (!*number)
                back();
            return;
        }
        if (k == 'l' && *number) {
            edit(2);
            return;
        }
        if (d >= 0 || k == '*' || k == '#') {
            size_t n = strlen(number);
            if (k == '*' && n == 1 && number[0] == '*')
                number[0] = '+';
            else if (n < 30) {
                number[n] = k;
                number[n + 1] = 0;
                if (!strcmp(number, "*#06#")) {
                    *number = 0;
                    page = DEVICE_ID;
                    open_identity();
                }
            }
            return;
        }
    }
    if (page == EDITOR) {
        if(editing==10 && k=='r' && !*entry){back();client_close();back();return;}
        if (editing==8 && k=='#'){mode=mode==4?2:mode+1;lastkey=-1;return;}
        if (editing==8 && k=='*')return;
        if (d >= 0) {
            tapkey(d);
            return;
        }
        lastkey = -1;
        if(k=='*' && editing!=3){symbol_sel=0;symbol_page=1;return;}
        if(k=='#' && editing!=3){mode=(mode+1)%7;lastkey=-1;return;}
        if(editing==3 && (k=='*'||k=='#')){
            size_t n=strlen(entry);
            if(n<30){entry[n]=k=='*'&&!n?'+':k;entry[n+1]=0;}
            return;
        }
        if(k=='r' && *entry){erase(entry);return;}
        if (!editing && k == 'l') {
            sms_begin(entry);
            return;
        }
        if (ok || k == 'l') {
            finish();
            return;
        }
    }
    if (k == 'r') {
        back();
        return;
    }
    if (page == INFO || page == VIEW) {
        if (ok)
            back();
        return;
    }
    if (page == RESTART || page == POWER_OFF) {
        if (k == 'o' && real && physical_key)
            reboot_phone(page == POWER_OFF);
        return;
    }
    if (page == CARD || page == NUMBER) {
        if (ok) {
            const char *num = page == NUMBER ? number : numbers[chosen];
            if (page == NUMBER && ussd_valid(num)) {
                go(USSD_CHECK);
                return;
            }
            if (!voice_number(num) || !copy_text(outgoing, sizeof outgoing, num))
                info(tr("Введите от 3 до 15 цифр. С + от 7"));
            else
                go(DIAL_CONFIRM);
        }
        return;
    }
    if (page == WATCH) {
        if (k == 'l')
            started = elapsed = 0;
        if (ok) {
            if (started) {
                elapsed += tick - started;
                started = 0;
            } else
                started = tick;
        }
        return;
    }
    if (page == CALENDAR) {
        if (ok) {
            month = today.tm_mon;
            year = 1900 + today.tm_year;
        } else if ((month += delta) < 0) {
            month = 11;
            year--;
        } else if (month > 11) {
            month = 0;
            year++;
        }
        return;
    }
    if (page == LIGHT) {
        if (ok) {
            save();
            back();
            return;
        }
        int b = brightness + delta * 10;
        brightness = b < 10 ? 10 : b > 100 ? 100 : b;
        led(brightness);
        return;
    }
    if (page == CALC) {
        calculate(k);
        return;
    }
    if (page == MENU && k == 'l') {
        if (SE && grid)
            selectitem();
        else {
            go(OPTIONS);
            sel = grid;
        }
        return;
    }
    items();
    if (!count)
        return;
    if (page == MENU && grid && (k == 'U' || k == 'D'))
        delta *= 3;
    sel = (sel + count + delta) % count;
    if (d == 0 && (page == QUICK || page == SETTINGS || page == APPS))
        d = 10;
    if (d > 0 && d <= count) {
        sel = d - 1;
        ok = 1;
    }
    if (ok)
        selectitem();
}
// Defer just the first digit. Commit it before another key-down even if
// the user rolls from one key to the next before releasing the first one.
static int desktop_digit(char key, int value) {
    if (page != HOME || sleeping || phone_state || alerting || booting) {
        digit_due = 0;
        return 0;
    }
    if (digit_due && (tick >= digit_due || (key == pending_digit && !value) ||
                      (key && key != pending_digit && value == 1))) {
        char first = pending_digit;
        int held = tick >= digit_due;
        digit_due = 0;
        if (!held) {
            press(first);
            menu_click(first);
        } else if (first == '0') {
            physical_key = 1;
            torch_toggle();
            physical_key = 0;
        } else {
            int index = first - '1';
            int n = speed_contact[index];
            if (!n || n>nc || !voice_number(numbers[n-1]) ||
                !copy_text(outgoing, sizeof outgoing, numbers[n-1]))
                pick_speed(index);
            else
                go(DIAL_CONFIRM);
        }
        return held || key == first || !key;
    }
    if (key >= '0' && key <= '9' && value == 1) {
        pending_digit = key;
        digit_due = tick + 800;
        last_input = tick;
        return 1;
    }
    return 0;
}
static char keycode(int code) {
    if (code >= KEY_1 && code <= KEY_9)
        return '1' + code - KEY_1;
    switch (code) {
    case KEY_0:
        return '0';
    case KEY_LEFT:
        return 'L';
    case KEY_RIGHT:
        return 'R';
    case KEY_UP:
        return 'U';
    case KEY_DOWN:
        return 'D';
    case KEY_LEFTALT:
        return 'l';
    case KEY_RIGHTALT:
        return 'r';
    case KEY_OK:
        return 'o';
    case KEY_SEND:
        return 'g';
    case KEY_POWER:
        return 'e';
    case KEY_SWITCHVIDEOMODE:
        return '*';
    case KEY_NUMERIC_POUND:
        return '#';
    }
    return 0;
}
static void ppm(FILE *f) {
    fprintf(f, "P6\n240 320\n255\n");
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            unsigned c = fb[y][x];
            fputc(c >> 16, f);
            fputc(c >> 8, f);
            fputc(c, f);
        }
}
static int keypad(void) {
    for (int i = 0; i < 32; i++) {
        char path[64], name[128] = {0};
        snprintf(path, sizeof path, "/dev/input/event%d", i);
        int fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
        if (fd < 0)
            continue;
        if (ioctl(fd, EVIOCGNAME(sizeof name - 1), name) > 0 && !strcmp(name, "mtk-kpd") &&
            !ioctl(fd, EVIOCGRAB, 1)) {
            fprintf(stderr, "grabbed %s %s\n", name, path);
            return fd;
        }
        close(fd);
    }
    return -1;
}
// The SPI console expects a complete 240x320 big-endian RGB565 snapshot.
// Keep the mmap current for screenshots, fbcon and earlier CT07 kernels.
#define CT07_PRESENT565 _IO('Q', 0x77)
static int present_fd = -1;
static uint16_t panel[H][W];
static inline uint16_t panel_pixel(unsigned c) {
    return htobe16(((c >> 8) & 0xf800) | ((c >> 5) & 0x7e0) | ((c >> 3) & 31));
}
static void flush(unsigned char *mem, struct fb_fix_screeninfo *f, struct fb_var_screeninfo *v) {
    vnc_publish();
    for (unsigned y = 0; y < H; y++) {
        unsigned *dst = (unsigned *)(mem + (v->yoffset + y) * f->line_length);
        for (unsigned x = 0; x < W; x++) {
            unsigned c = fb[y][x];
            if (present_fd >= 0)
                panel[y][x] = panel_pixel(c);
            dst[x] = 0xff000000 | (((c >> 16) & 255) << v->red.offset) |
                     (((c >> 8) & 255) << v->green.offset) | ((c & 255) << v->blue.offset);
        }
    }
    if (present_fd >= 0 && ioctl(present_fd, CT07_PRESENT565, panel) < 0 &&
        errno != EINTR && errno != EAGAIN)
        present_fd = -1;
}
#include "charging.h"
static volatile sig_atomic_t reload;
static void request_reload(int sig) {
    (void)sig;
    reload = 1;
}
static void headset_dispatch(char key) {
    if (phone_state) {
        physical_key = 1;
        call_keys(key);
        physical_key = 0;
    } else if ((fm_fd >= 0 || page == FM_PANEL) && !alerting) {
        fm_key(key);
    } else if (play_fd >= 0 && !alerting) {
        player_control(key);
    }
}

static int music_sleep(void) {
    if (sleeping || phone_state || alerting || page != AUDIO || play_fd < 0 ||
        !player_ready || progress.video || tick - last_input < screen_time * 1000)
        return 0;
    sleeping = 2;
    dim = 1;
    led(0);
    return 1;
}

static int icon_moving(void){
    if(sleeping || phone_state || alerting || !pulse)return 0;
    if(page==ICON_MODES){
        for(int i=0;i<3;i++)
            if(tick-pulse<icon_duration(preview_icons[i],sel))return 1;
        return 0;
    }
    return page==MENU && grid && tick-pulse<icon_duration(SE?se_icons[sel]:sel,icon_mode);
}
#include "shot-key.h"
#include "volume-keys.h"
int main(int argc, char **argv) {
    tick = last_input = now();
    int offline = argc == 2 && !strcmp(argv[1], "--offline-charge");
    if (argc == 4 && !strcmp(argv[1], "--charge-preview")) {
        int capacity = atoi(argv[2]);
        charge_draw(capacity, capacity != 100, capacity == 100, atoi(argv[3]));
        ppm(stdout);
        return 0;
    }
    if (!offline) stats();
    if (argc == 3 && !strcmp(argv[1], "--preview")) {
        wallpaper();
        for (const char *s = argv[2]; *s; s++) {
            tick += 160;
            press(*s);
        }
        render();
        ppm(stdout);
        return 0;
    }
    if ((!offline && argc != 1) || access("/etc/ct07-buildroot", F_OK))
        return 64;
    if (!access("/usr/share/ct07/capture.conf", R_OK))
        setenv("ALSA_CONFIG_PATH", "/usr/share/alsa/alsa.conf:/usr/share/ct07/capture.conf", 1);
    real = 1;
    brightness = 70;
    signal(SIGUSR1, request_reload);
    signal(SIGPIPE, SIG_IGN);
    boot_time = tick;
    booting = 1;
    int fd = open("/dev/fb0", O_RDWR | O_CLOEXEC), tty = open("/dev/tty1", O_RDWR | O_CLOEXEC);
    struct fb_fix_screeninfo f;
    struct fb_var_screeninfo v;
    if (fd < 0 || ioctl(fd, FBIOGET_FSCREENINFO, &f) || ioctl(fd, FBIOGET_VSCREENINFO, &v)) {
        perror("fb0");
        return 1;
    }
    if (v.xres != W || v.yres != H || v.bits_per_pixel != 32 || f.line_length < W * 4 ||
        f.line_length > 4096 || f.line_length % 4 || f.smem_len / f.line_length < H ||
        v.yoffset > f.smem_len / f.line_length - H || v.red.offset > 16 || v.blue.offset > 16 ||
        v.green.offset > 16)
        return 2;
    unsigned char *mem = mmap(NULL, f.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (mem == MAP_FAILED) {
        perror("mmap");
        return 3;
    }
    if (!access("/sys/module/mtkfb/parameters/ct07_frames", F_OK))
        present_fd = fd;
    int keys = keypad();
    if (keys < 0 && !offline) {
        perror("keypad");
        return 4;
    }
    if (tty >= 0)
        ioctl(tty, KDSETMODE, KD_GRAPHICS);
    keypad_dark();
    if (offline) return charge_loop(mem, &f, &v, keys);
    fprintf(stderr, "fb0 %ux%u stride %u RGB %u/%u/%u\n", v.xres, v.yres, f.line_length,
            v.red.offset, v.green.offset, v.blue.offset);
    umask(077);
    mkdir("/run/phone", 0700);
    pkg_init();
    load();
    clock_init();
    cellular();
    clock_labels_refresh();
    booting=saver_style[BOOT_PAPER]!=DISABLED;
    // An ADB install can stage an already decoded theme for the next safe UI reload.
    if (!access(NTH_FILE, R_OK) && !unlink(NTH_FILE ".apply")) {
        theme=4;
        background=-1;
        grid=1;
    }
    media_volume(level);
    struct stat unread_stat = {0};
    unread = !stat(INBOX_PATH "/.unread", &unread_stat);
    if (unread) sms_update_notice();
    wallpaper();
    save();
    led(brightness);
    mkfifo("/run/keys", 0600);
    int inject = open("/run/keys", O_RDWR | O_NONBLOCK | O_CLOEXEC);
    fm_load();
    unlink(JACK_RELEASED);
    wired_headphones = jack_refresh(tick);
    if (wired_headphones < 0) wired_headphones = 0;
    struct pollfd input[] = {{keys, POLLIN, 0}, {inject, POLLIN, 0}, {-1, POLLIN, 0},
                             {headset_input(), POLLIN, 0}, {-1, POLLIN, 0}, {-1, POLLIN, 0}, {-1, POLLIN, 0}, {-1, POLLIN, 0}, {-1, POLLIN, 0}, {-1, POLLIN, 0}, {-1, POLLIN, 0}, {-1,POLLIN,0}, {-1,POLLIN,0}};
    int dirty = 1;
    int64_t next = tick + 2500, repeat = 0;
    char held = 0;
    int64_t call_poll = 0, usb_poll = 0, power_since = 0;
    for (;;) {
        if (update_restart && page==HOME && !task_parked())reload=1;
        if (reload && !rat_pid && !update_pid && !task_parked() && !vpn_pid && !wifi_pid && !alerting && !tone_pid && !phone_state && !audio_pid && !fm_pid && !jpid && !worker && !usb_worker &&
            page == HOME && !cam_pid && !shutter_pid && !gps_pid) {
            save();
            vnc_stop();
            keypad_dark();
            execl("/usr/bin/ct07", "ct07", (char *)0);
            reload = 0;
        }
        if (dirty && sleeping != 2) {
            render();
            visuals();
            shot_frame();
            flush(mem, &f, &v);
            dirty = 0;
        }
        input[2].fd = fm_fd >= 0 ? fm_fd : play_fd;
        input[6].fd = java_paused?-1:fd_app;
        input[4].fd = (js_used == 5 && !js_left) ? -1 : js_pipe;
        input[5].fd = js_control;
        input[7].fd = shell_fd;
        if (cta_pcm_fd>=0 && !cta_pcm_allowed()) cta_pcm_close();
        input[8].fd = (page==CT_APP && !sleeping && !phone_state && !alerting) ? cta_fd : -1;
        input[9].fd = chrome_fd;
        input[10].fd = vnc_fd;
        input[11].fd = client_fd;
        input[12].fd = gif_active() && gif_used<sizeof gif_next ? gif_socket : -1;
        int moving=icon_moving();
        int r = poll(input, sizeof input / sizeof *input,
                     js_pid > 0 && js_control < 0 ? 10 :
                     task_due || left_due || headset_tap || digit_due || chrome_click_due ? 30 :
                     android_app && mouse_timed() ? 20 :
                     page == VIEWFINDER ? 40 : held || booting || moving ? 30
                     : page == WATCH && started                              ? 100
                     : sleeping == 1 ? (saver_style[SLEEP_PAPER]==ORIGINAL ? 80 : 40)
                     : page==STYLE_PREVIEW && !sleeping ? 40
                                                                             : wall_timeout());
        tick = now();
        if(update_pid && page==UPDATE_PROGRESS){update_read();dirty=1;}
        if(toast_end>0 && tick>=toast_end){toast_end=0;dirty=1;}
        if(input[12].fd>=0 && input[12].revents)gif_read();
        if(gif_active() && gif_used==sizeof gif_next && tick>=gif_due){gif_display(rgb);dirty=1;}
        if(wall_active() && tick>=wall_due)dirty |= wall_step();
        if (r < 0 && errno != EINTR) {
            keypad_dark();
            return 5;
        }
        if(vnc_fd>=0 && input[10].revents){
            unsigned char key[8194];
            ssize_t n=recv(vnc_fd,key,sizeof key-1,MSG_DONTWAIT|MSG_TRUNC);
            if(!n || (n<0 && errno!=EAGAIN && errno!=EINTR)){
                int failed=!vnc_ready;
                vnc_stop();
                if(failed && page==VNC_PANEL)info(tr("VNC недоступен"));
            } else if(n==1 && key[0]=='+') vnc_ready=1;
            else if(n>1 && n<(ssize_t)sizeof key && key[0]=='P' && !vnc_private()){
                key[n]=0;
                clip_set((char*)key+1);
                explicit_bzero(key,sizeof key);
            }
            else if(n==1 && page==VNC_PANEL && !phone_state && !alerting && (key[0]=='r'||key[0]=='e')){
                press(key[0]);
            }
            else if(!vnc_private() && page!=VNC_PANEL && !phone_state && !alerting){
                if(n==1 && key[0] && strchr("UDLRolrge0123456789*#",key[0]))press(key[0]);
                if(n==3 && page==CHROMIUM && key[0]=='C' && key[1]<240 && key[2]<240){
                    chrome_x=key[1];chrome_y=key[2];chrome_click_due=0;chrome_hidden=0;press('5');
                }
            }
            dirty=1;
        }
        if (client_fd>=0 && input[11].revents){client_update();dirty=1;}
        if(qms_due && tick>=qms_due && client_fd>=0 && client_id==0 && client_mode=='H' &&
           page==CLIENTS && panel_owner<0 && !client_detail && !client_sel && !left_due &&
           !sleeping && !dim && !phone_state && !alerting){
            qms_due=tick+30000;
            client_request('r',"");
        }
        if(client_pending && client_id==4 && page==CLIENTS && panel_owner<0 && !client_detail &&
           !client_sel && (client_mode=='L'||client_mode=='H')){
            client_pending=0;
            client_request('r',"");
        }
        if (chrome_fd>=0 && input[9].revents) {chrome_update();dirty=1;}
        if (cta_fd >= 0 && input[8].revents) dirty |= cta_receive();
        if (shell_fd >= 0 && input[7].revents) dirty |= shell_poll();
        if (input[0].revents & (POLLHUP | POLLERR)) {
            keypad_dark();
            return 6;
        }
        if (fm_fd >= 0 && input[2].revents & POLLIN)
            dirty |= fm_receive() && (page == FM_PANEL || page == HOME);
        if (play_fd >= 0 && input[2].revents & POLLIN)
            dirty |= receive_player() && (page == AUDIO || page == HOME);
        if (fd_app >= 0 && input[6].revents & POLLIN) {
            int n = recv(fd_app, pending + got, sizeof pending - got, MSG_DONTWAIT);
            if (n > 0)
                got += n;
            if (got == sizeof pending) {
                memcpy(rgb, pending, sizeof rgb);
                got = 0;
                have_frame = dirty = 1;
            }
        }
        if (js_control >= 0 && input[5].revents) js_status();
        if (js_pipe >= 0 && input[4].revents) js_read();
        if (input[3].revents & (POLLERR | POLLHUP | POLLNVAL)) {
            close(input[3].fd);
            input[3].fd = -1;
        }
        if (input[3].fd < 0 || wired_headphones != JACK_HEADSET ||
            (!phone_state && (alerting || (fm_fd < 0 && page != FM_PANEL && (play_fd < 0 || busy_audio_stop)))))
            headset_reset();
        if (headset_tap && tick > headset_tap) {
            char k = headset_timeout(tick, phone_state);
            if (k && jack_type() == JACK_HEADSET)
                headset_dispatch(k);
            dirty = 1;
        }
        if (input[3].revents & POLLIN) {
            struct input_event ev;
            while (read(input[3].fd, &ev, sizeof ev) == sizeof ev) {
                if (ev.type == EV_SYN && ev.code == SYN_DROPPED) headset_reset();
                if (ev.type != EV_KEY || jack_type() != JACK_HEADSET)
                    continue;
                if (!phone_state && (alerting || (fm_fd < 0 && page != FM_PANEL && (play_fd < 0 || busy_audio_stop))))
                    continue;
                char k = headset_key(ev.code, ev.value, tick, phone_state);
                if (k) headset_dispatch(k);
                dirty = 1;
            }
        }
        if (input[0].revents & POLLIN) {
            struct input_event ev;
            while (read(keys, &ev, sizeof ev) == sizeof ev) {
                if (ev.type == EV_SYN && ev.code == SYN_DROPPED) {
                    held = 0;
                    if (android_app) {
                        if (mouse.five || (mouse.visible && mouse.ok == OK_LONG))
                            touch_at(3, mouse.x, mouse.y);
                        mouse_reset();
                        dirty = 1;
                    }
                    left_cancel();volume_reset();
                    power_since = digit_due = task_due = 0;
                }
                if (ev.type != EV_KEY)
                    continue;
                char k = keycode(ev.code);
                // Catch the physical press before deferred shortcuts consume it.
                keypad_event(k, ev.value, sleeping);
                if (page==CT_APP && cta_game && !sleeping && !phone_state && !alerting &&
                    k && k!='e' && k!='r') {
                    held=0;
                    if (ev.value==1) {
                        physical_key=1;
                        press(k);
                        physical_key=0;
                        dirty=1;
                    } else if (!ev.value) cta_game_key(k,1);
                    continue;
                }
                if(left_due || ev.code==KEY_LEFTALT){
                    dirty=1;
                    if(left_event(ev.code,ev.value)){held=0;continue;}
                }
                if(task_event(k,ev.value)){held=0;dirty=1;continue;}
                if (desktop_digit(k, ev.value)) {
                    held = 0;
                    dirty = 1;
                    continue;
                }
                if (ev.code == KEY_POWER && !ev.value)
                    power_since = 0;
                if (sleeping && !phone_state && !alerting && ev.code != KEY_POWER) {
                    held = 0;
                    continue;
                }
                if(ev.code==KEY_VOLUMEUP || ev.code==KEY_VOLUMEDOWN){
                    dirty|=volume_event(ev.code==KEY_VOLUMEUP?1:2,ev.value,&held,&repeat);
                    continue;
                }
                if(ev.value==1)vol_repeat=0;
                if (ev.value == 1)
                    power_since = ev.code == KEY_POWER && !sleeping && page == HOME && !phone_state && !alerting ? tick : 0;
                if (!ev.value && k == held)
                    held = 0;
                if (page == JAVA && !phone_state && !alerting && k && !ev.value) {
                    if (android_app) {
                        android_key(k, 1);
                        dirty = 1;
                    } else
                        java_key(k, 1);
                }
                if (ev.value != 1)
                    continue;
                if (!k)
                    continue;
                held = strchr("UDLR", k) && !(android_app && mouse.visible) ? k : 0;
                repeat = tick + (android_app ? 320 : 400);
                physical_key = 1;
                press(k);
                menu_click(k);
                physical_key = 0;
                dirty = 1;
            }
        }
        if (input[1].revents & POLLIN) {
            char b[80];
            int n = read(inject, b, sizeof b);
            for (int i = 0; i < n; i++) {
                if (page == SHELL || page == SHELL_CONFIRM) break;
                if (b[i] == '!' && !client_private() && page != DEVICE_ID && page != VIEWFINDER && page != GPS_PANEL) {
                    render();
                    FILE *s = fopen("/run/snap.tmp", "wb");
                    if (s) {
                        ppm(s);
                        fclose(s);
                        rename("/run/snap.tmp", "/run/snap.ppm");
                    }
                } else if (strchr("UDLRolrge0123456789*#", b[i])) {
                    press(b[i]);
                    dirty = 1;
                }
            }
        }
        if (java_exit_deadline && tick >= java_exit_deadline) {
            endjava();
            if (page == JAVA) back();
            dirty = 1;
        }
        if (android_app && page == JAVA && !phone_state && !alerting)
            dirty |= mouse_update();
        dirty |= chrome_click_update(page==CHROMIUM && panel_owner!=CHROMIUM);
        if (digit_due && desktop_digit(0, 0)) dirty = 1;
        if(sleeping){volume_reset();left_cancel();}
        dirty|=left_timeout();dirty|=task_timeout();
        if(shot_note && tick>=shot_until){shot_note=NULL;dirty=1;}
        if (held && tick >= repeat) {
            if (!sleeping) keypad_touch();
            press(held);
            repeat = tick + (play_fd >= 0 ? 270 : android_app ? 95 : 130);
            dirty = 1;
        }
        if (wifi_scanned && tick >= wifi_scanned) {
            wifi_scanned = 0;
            if (page == WIFI_PANEL) {
                wifi_list();
                if (sel >= profile_count + 3) sel = 2;
                dirty = 1;
            }
        }
        if (tick >= call_poll) {
            int prev = phone_state, old = pdp;
            check_call();
            int jack = jack_refresh(tick);
            if (jack >= 0 && jack != wired_headphones) {
                wired_headphones = jack;
                if (fm_fd>=0) fm_stop();
                headset_reset();
                show_controls = tick + 3000;
                dirty = 1;
            }
            if (page == HOME && bt_visible && !phone_state && !alerting && !sleeping) {
                bt_poll();
                if (bt_job == 2 || bt_confirm) {
                    go(BLUETOOTH);
                    dirty = 1;
                }
            }
            if (page == BLUETOOTH || page == BT_PAIR) {
                int waiting=bt_job==2 || bt_confirm;
                bt_poll();
                if(!waiting && (bt_job==2||bt_confirm)){
                    sleeping=dim=0;last_input=tick;led(brightness);
                }
                dirty = 1;
            }
            if (page == STK_MENU) {
                struct stat st;
                if (!stat("/run/toolkit", &st) && st.st_ino != stk_inode) {
                    load_stk();
                    sel = 0;
                    dirty = 1;
                    if (stk_kind == 33)
                        info(stk_title);
                }
            }
            struct stat marker = {0};
            int has_sms = !stat(INBOX_PATH "/.unread", &marker);
            if (has_sms && (!unread || marker.st_mtim.tv_sec != unread_stat.st_mtim.tv_sec ||
                            marker.st_mtim.tv_nsec != unread_stat.st_mtim.tv_nsec)) {
                refresh_mail();
                int fresh = sms_update_notice();
                if (page == READER && reader_sms &&
                    mail_contains(&inbox[opened_mail], sms_notice.anchor))
                    sms_notice.hidden = 1;
                if (fresh && !phone_state && !alerting && !sms_notice.hidden) {
                    if (page == LOCK || (page == HOME && !sleeping)) {
                        sleeping = dim = 0;
                        last_input = tick;
                        led(brightness);
                    }
                    vibrate(200);
                    if (!audio_pid && !fm_pid && !js_pid)
                        tone(sms_tone == 3 ? 4 : sms_tone, 0);
                }
                dirty = 1;
            }
            unread_stat = marker;
            unread = has_sms;
            if (clock_tick() || (timer_end && (page == TIMER_SET || page == ORG)))
                dirty = 1;
            if ((android_app || mre_app) && page == JAVA &&
                (phone_state || alerting || (!have_frame && tick - app_start > 15000))) {
                int was_mre = mre_app;
                endjava();
                back();
                if (!phone_state && !alerting)
                    info(was_mre ? tr("Тайм-аут MRE") : tr("Тайм-аут Android"));
                dirty = 1;
            }
            if (play_fd >= 0 && !busy_audio_stop &&
                (alerting || (!player_ready && tick > show_controls + 12000))) {
                busy_audio_stop = alerting != 0;
                kill(audio_pid, SIGINT);
            }
            if (gps_poll()) dirty = 1;
            if (lock_if_idle())
                dirty = 1;
            if (page != READER) {
                int nested = 0;
                for (int i = 0; i < depth; i++)
                    nested |= stack[i][0] == READER;
                if (!nested)
                    reader_sms = ussd_read = 0;
            }
            if (page == USSD_WAIT) {
                int code = readnum("/run/ussd", 9);
                if (code != 9 || tick > ussd_limit) {
                    FILE *f = fopen("/run/ussd", "r");
                    char buf[1500];
                    if (f && fgets(buf, sizeof buf, f) && fgets(buf, sizeof buf, f) &&
                        strlen(buf) > 1) {
                        buf[strcspn(buf, "\n")] = 0;
                        page = READER;
                        ussd_read = 1;
                        sel = hist = nr = nu = 0;
                        lines(buf, -1);
                    } else {
                        back();
                        info(code == 4 ? tr("USSD недоступен\nОтвет сети 4") : tr("Нет ответа USSD"));
                    }
                    if (f)
                        fclose(f);
                    dirty = 1;
                }
            }
            call_poll = tick + 300;
            if (prev || phone_state || old != pdp || page == DIAL_CONFIRM)
                dirty = 1;
        }
        if (power_since && tick - power_since >= 1500) {
            power_since = 0;
            if (page == HOME && !phone_state && !alerting) {
                go(POWER_MENU);
                dirty = 1;
            }
        }
        if(page==MULTITOOL && !tools_ui.paused && tick>=tools_ui.next && !phone_state && !alerting && !sleeping){
            tool_sample();
            dirty=1;
        }
        if (tick >= usb_poll) {
            dirty |= usb_event(readnum(usb_online, -1), held);
            dirty |= adb_poll();
            if(page==HAPP && vpn_pid)dirty=1;
            if(vnc_fd>=0 && (vnc_wifi ? !vnc_same_network() : usb_present==0 || readnum("/run/usb-mode",0)!=4)){
                vnc_stop(); dirty=1;
            }
            usb_poll = tick + 200;
        }
        if (page == VIEWFINDER) {
            if (phone_state || alerting || (!movie.f && tick - last_input > 90000)) {
                cam_switching = 0;
                camera_end();
                back();
                dirty = 1;
            } else if (next_frame()) {
                dirty = 1;
            } else if (cam_shared && tick - cam_tick > 12000) {
                camera_end();
                back();
                info(tr("Нет изображения"));
                dirty = 1;
            }
            if (movie.f) {
                movie_update();
                dirty = 1;
            }
        }
        if (page == DEVICE_ID) {
            if (phone_state || alerting || tick - last_input >= 20000 ||
                tick - last_input >= screen_time * 1000) {
                clear_identity();
                back();
                dirty = 1;
            } else if (read_identity())
                dirty = 1;
        }
        if (page == SMS_CONFIRM && tick >= sms_deadline) {
            back();
            dirty = 1;
        }
        if (page == SMS_WAIT) {
            sms_check();
            dirty = 1;
        }
        if(page==EDITOR && editor_secret() && lastkey>=0 && tick>=deadline) {
            lastkey=-1;
            dirty=1;
        }
        if (unlock && tick >= deadline) {
            unlock = 0;
            dirty = 1;
        }
        if (tick >= next) {
            stats();
            rat_restore();
            next = tick + 3000;
            dirty = 1;
        }
        if (page == WATCH && started)
            dirty = 1;
        if (booting) {
            if (tick - boot_time >= (saver_style[BOOT_PAPER]==CUSTOM ? 3500 : 1350))
                booting = 0;
            dirty = 1;
        }
        if (moving || icon_moving() || (page==STYLE_PREVIEW && !sleeping))
            dirty = 1;
        web_images_next();
        if(fm_timer()) dirty=1;
        music_sleep();
        if (!phone_state && page != SMS_WAIT && page != AUDIO && page != JAVA && page != VIEWFINDER &&
            !gps_pid && !gps_retry_at && !(page == WATCH && started) && tick - last_input > screen_time * 1000) {
            if (!sleeping) {
                sleeping = saver_style[SLEEP_PAPER]==DISABLED ? 2 : 1;
                dim = 1;
                led(sleeping==2 ? 0 : 12);
            }
            if (tick - last_input > (screen_time + 30) * 1000 && sleeping == 1) {
                sleeping = 2;
                led(0);
            }
            if (sleeping == 1)
                dirty = 1;
        }
        keypad_timeout(sleeping);
        int status;
        pid_t p;
        while ((p = waitpid(-1, &status, WNOHANG)) > 0) {
            if(task_reaped(p)){dirty=1;continue;}
            if(p==rat_pid){rat_done(status);dirty=1;}
            else if(p==update_pid){update_finished(status);dirty=1;}
            else if(p==shot_pid){
                shot_pid=0;
                shot_notice(status?tr("Ошибка сохранения"):tr("Снимок сохранён"));
                if(!status && page==FILES && kind==15 && !marked_count)scan();
                dirty=1;
            }else if(p==wall_pid){wall_done(status);dirty=1;}
            else if(p==vpn_pid){vpn_finished(status);dirty=1;}
            else if (p == vnc_pid) vnc_pid=0;
            else if (p == client_pid) client_pid=0;
            else if (p == chrome_pid) chrome_pid=0;
            else if (p == cta_pid) cta_pid = 0;
            else if (p == shell_pid) shell_pid = 0;
            else if (p == js_pid) js_finished(status);
            else if (p==cta_pcm_pid) {
                cta_pcm_pid=0;
                cta_pcm_close();
                cta_pcm_retry=tick+1000;
            }
            else if(p==click_pid) click_pid=0;
            else if (p == wifi_pid) {
                wifi_done(WIFEXITED(status) ? WEXITSTATUS(status) : 1);
                dirty = 1;
            } else if (p == fm_pid) {
                fm_pid = 0;
                if (fm_fd >= 0) {
                    fm_failed = status != 0 && wired_headphones;
                    fm_stop();
                }
                dirty = 1;
            } else if (p == gps_pid) {
                gps_done(status);
                dirty = 1;
            } else if (p == cam_pid) {
                cam_pid = 0;
                camera_end();
                if (page == VIEWFINDER) {
                    if (cam_switching && camera_begin(!cam_front)) {
                        if (depth) stack[depth-1][1] = cam_front+2*video_mode;
                    } else {
                        back();
                        info(WIFEXITED(status) && WEXITSTATUS(status) == 42 ? tr("Нужен заводской раздел system CT07") : tr("Ошибка камеры"));
                    }
                }
                dirty = 1;
            } else if (p == shutter_pid) {
                shutter_pid = 0;
                cam_saved = status ? -1 : 1;
                shot_tick = tick;
                dirty = 1;
            } else if (p == usb_worker) {
                usb_done(status);
                dirty = 1;
            } else if (p == tone_pid) {
                tone_pid = 0;
                if (status && phone_state == INCOMING && ringtone == 3 && !ring_silent)
                    tone(0, 0);
                if (status && !phone_state &&
                    (page == RING_LIST || page == SMS_LIST || page == VOLUME)) {
                    info(tr("Ошибка мелодии"));
                    dirty = 1;
                }
            } else if (p == audio_pid) {
                stopped(status);
                dirty = 1;
            } else if (p == jpid) {
                int was_android = android_app, was_mre = mre_app;
                int paused=java_paused;
                jpid = 0;
                endjava();
                if(paused){home_notice(tr("Игра завершена"));dirty=1;continue;}
                back();
                if (status) {
                    int code = WIFEXITED(status) ? WEXITSTATUS(status) : 0;
                    info(was_mre ? (code == 51 ? tr("Формат VXP не поддержан") :
                                    code == 53 ? tr("Ошибка запуска MRE") : tr("Ошибка приложения MRE")) :
                         was_android ? tr("Ошибка запуска APK") :
                         code == 41 ? tr("Скопируйте ct07-java.tgz в корень карты памяти") :
                         code == 42 ? tr("Проверьте файл ct07-java.tgz") :
                         code == 43 ? tr("Мало памяти для Java") :
                         code == 44 ? tr("Java ещё загружается") : tr("Ошибка запуска Java"));
                }
                dirty = 1;
            } else if (p == worker) {
                web_done(status);
                dirty = 1;
            }
        }
    }
}
