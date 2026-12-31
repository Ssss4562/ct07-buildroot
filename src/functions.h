#pragma once
// The original actions still use the same keypad handlers and confirmation screens.
static int panel_owner = -1, panel_sel;
static const char *action_text[14];
static char action_key[14];
static int action_count;
static void action(const char *text, char key) {
    if (action_count >= 14)
        return;
    action_text[action_count] = text;
    action_key[action_count++] = key;
}
static void app_actions(void) {
    action_count = 0;
    if (phone_state || alerting)
        return;
    switch (page) {
    case SLEEP_STYLE:
    case INTRO_STYLE:
        if(sel!=DISABLED)action(tr("Просмотр"),'v');
        action(sel==CUSTOM?tr("Выбрать файл"):tr("Выбрать"),'o');
        action(tr("Назад"),'r');
        return;
    case TASKS:
        action(sel?tr("Вернуться"):tr("Рабочий стол"),'o');
        if(task_can_close())action(tr("Закрыть приложение"),'J');
        return;
    case CLIENTS:
        if(client_detail || !client_mode || strchr("QYVW",client_mode))return;
        if(client_id==0 && client_mode=='J'){
            action(tr("Перейти к сообщению в теме"),'o');
            action(tr("К результатам"),'r');
            return;
        }
        if(client_id==0 && client_mode!='E' && strcmp(client_data+1,"4PDA"))action(tr("Найти на странице  2"),'2');
        if(client_id==0 && client_mode=='T'){
            action(tr("Ответить в теме  1"),'1');
            action(tr("Снимок под спойлером  4"),'4');
            if(client_count)action(tr("Скачать файл  3"),'3');
        }
        if(client_mode=='H'){
            action(client_id==0?tr("Написать в QMS  1"):tr("Написать  1"),'1');
            if(client_id==1){
                action(tr("Отправить файл  2"),'2');
                if(client_count)action(tr("Скачать  3"),'3');
            }
        }
        if(client_mode=='M')action(tr("Поиск  1"),'1');
        if(client_count&&client_mode!='E')action(tr("Открыть"),'o');
        if(client_mode!='E')action(tr("Обновить"),'@');
        action(tr("Закрыть"),'X');
        return;
    case CHROMIUM:
        if(client_mode=='B'){
            if(client_id==3){
                if(client_manual_code())action(tr("Ввести код Яндекса  0"),'0');
                action(tr("Ввод для Яндекса  1"),'1');
                action(tr("Ввод (Enter)  3"),'3');
                action(tr("Стереть знак  7"),'7');
            }
            action(tr("Масштаб  9"),'9');
            action(tr("Отмена"),'X');
            return;
        }
        action(tr("Масштаб  9"),'9');
        action(tr("Копировать адрес"),'c');
        action(tr("Ввести текст  1"),'1');
        action(tr("Ввод (Enter)  3"),'3');
        action(tr("Стереть знак  7"),'7');
        action(tr("Адрес или поиск"),'A');
        action(tr("Обновить"),'@');
        action(chrome_slow?tr("Обычный курсор  0"):tr("Точный курсор  0"),'0');
        action(tr("Вниз на экран  #"),'#');
        action(tr("Вверх на экран  *"),'*');
        action(tr("Текстовый режим"),'Z');
        action(tr("Закрыть страницу"),'X');
        return;
    case SHELL:
        if (shell_fd >= 0) {
            action(tr("Прервать (Ctrl+C)"), 'I');
            action(tr("Очистить строку"), 'X');
            action(tr("Символы"), '*');
            action(tr("Предыдущая команда"), 'L');
            action(tr("Следующая команда"), 'R');
        }
        action(tr("Очистить экран"), 'C');
        action(tr("Закрыть Shell"), 'Q');
        return;
    case EDITOR:
        if (!editing)
            action(tr("Отправить SMS"), 'l');
        action(editing==10 ? tr("Готово") : editing==9 ? (client_mode=='M'?tr("Искать"):client_id==0&&client_mode=='T'?(reply_fd>=0?tr("Проверить ответ"):tr("Опубликовать")):tr("Отправить"))
               : editing == 7 ? tr("Вставить") : editing == 4 ? tr("Открыть")
               : editing == 3 || editing == 5 || editing == 8 ? tr("Готово")
                                              : tr("Сохранить"),
               'o');
        if(editing==9 && client_id==0 && client_mode=='T'){
            action(reply_fd<0?tr("Прикрепить фото"):tr("Заменить фото"),'F');
            if(reply_fd>=0)action(tr("Убрать фото"),'A');
        }
        if (editing != 3) {
            if (editing!=8) action(tr("Символы и смайлы"), '*');
            action(tr("Сменить раскладку"), '#');
        }
        if (editing!=5 && editing!=8 && editing!=10 && !(editing==7 && client_mode=='B')){
            if (*entry) {action(tr("Копировать"),'c');action(tr("Вырезать"),'x');}
            if (*clipboard) {action(tr("Вставить из буфера"),'p');action(tr("Очистить буфер"),'z');}
        }
        if (*entry)
            action(tr("Стереть знак"), 'r');
        action(tr("Отмена"), '!');
        return;
    case APP_LIBRARY:
        items();
        if(sel<count-3){
            action(tr("Открыть"),'o');
            action(tr("Удалить приложение"),'X');
        }else action(tr("Выбрать"),'o');
        action(tr("Установить…"),'I');
        action(tr("Назад"),'r');
        return;
    case FILES:
        if(kind==12 || kind==16 || kind==17){action(tr("Выбрать"),'o');action(tr("Назад"),'r');return;}
        if(kind==14){action(nf&&!folder[sel]?tr(paper_label[pick_target]):tr("Открыть"),'o');action(tr("Назад"),'r');return;}
        if(nf && !marked_count && !folder[sel] && photo(files[sel])){
            action(tr("На рабочий стол"),'W');
            action(tr("Заставка сна"),'z');
            action(tr("При включении"),'b');
        }
        if(kind==13){action(nf&&!folder[sel]?tr("Установить"):tr("Открыть"),'o');action(tr("Назад"),'r');return;}
        if (nf && !marked_count)
            action(tr("Открыть"), 'o');
        if (!marked_count && nf && !folder[sel] && ends(files[sel], ".jar"))
            action(tr("Запуск с интернетом"), 'N');
        if(nf && !marked_count && !folder[sel] && app_file(files[sel]) && strcmp(path,app_dir(files[sel])))
            action(tr("Установить"),'I');
        if (marked_count || (nf && !folder[sel])) {
            action(tr("Отправить по Bluetooth"), 'B');
            action(marked_count ? tr("Удалить отмеченные") :
                   app_file(files[sel]) && !strcmp(path,app_dir(files[sel])) ? tr("Удалить приложение") : tr("Удалить"), 'X');
        }
        if (nf && !folder[sel])
            action(file_mark[sel] ? tr("Снять метку  *") : tr("Отметить  *"), '*');
        if (nf) action(tr("Отметить все файлы"), 'M');
        if (marked_count) action(tr("Снять все метки"), 'C');
        if (nf && !folder[sel] && ends(files[sel], ".mp3")) {
            action(tr("На звонок"), 'J');
            action(tr("На SMS"), 'K');
        }
        if((kind==2 || kind==11) && !strcmp(path,files_root()) && !marked_count)
            action(tr("Установить из файла"),'A');
        action(tr("Обновить"), 'l');
        break;
    case WINAMP:
        action(tr("Открыть музыку"), '1');
        action(tr("Режим повтора"), '2');
        action(tr("Перемешать"), '3');
        return;
    case AUDIO:
        if (play_fd >= 0) {
            action(progress.paused ? tr("Продолжить") : tr("Пауза"), 'o');
            action(tr("Следующий"), '#');
            action(tr("Предыдущий"), '*');
            action(tr("Вперёд на 10 с"), 'R');
            action(tr("Назад на 10 с"), 'L');
            action(tr("Громче"), 'U');
            action(tr("Тише"), 'D');
        }
        action(tr("Остановить"), play_fd >= 0 ? 's' : 'r');
        if (music_active()) {
            action(tr("Свернуть"), 'e');
            action(tr("Открыть музыку"), '1');
            action(tr("Режим повтора"), '2');
            action(tr("Перемешать"), '3');
        }
        return;
    case VIEWFINDER:
        if(qr_mode())return;
        if (movie.f) {
            action(tr("Завершить запись"), 'o');
            return;
        }
        action(video_mode ? tr("Записать видео") : tr("Сделать снимок"), 'o');
        action(tr("Сменить камеру"), 'l');
        action(video_mode ? tr("Режим фото") : tr("Режим видео"), '0');
        break;
    case IMAGE:
        action(tr("На рабочий стол"),'W');
        action(tr("Заставка сна"),'z');
        action(tr("При включении"),'b');
        action(tr("Следующее"), 'R');
        action(tr("Предыдущее"), 'L');
        break;
    case CALC:
        action(tr("Сброс"), 'l');
        action(tr("Результат"), 'o');
        break;
    case WATCH:
        action(tr("Сброс"), 'l');
        action(started ? tr("Пауза") : tr("Старт"), 'o');
        break;
    case CALENDAR:
        action(tr("Сегодня"), 'o');
        action(tr("Следующий месяц"), 'R');
        action(tr("Прошлый месяц"), 'L');
        break;
    case VOLUME:
        action(tr("Слушать"), 'l');
        action(tr("Громче"), 'R');
        action(tr("Тише"), 'L');
        action(tr("Готово"), 'o');
        break;
    case LIGHT:
        action(tr("Ярче"), 'R');
        action(tr("Темнее"), 'L');
        action(tr("Сохранить"), 'o');
        break;
    case ALARM_SET:
    case TIMER_SET:
        action(tr("Выключить"), 'l');
        action(page == TIMER_SET ? tr("Запустить") : tr("Сохранить"), 'o');
        break;
    case RING_LIST:
    case SMS_LIST:
        if (sel != count - 1) action(tr("Слушать"), 'l');
        action(sel == count - 1 ? tr("Импорт MP3") : tr("Выбрать"), 'o');
        break;
    case GPS_PANEL:
        action(gps_pid || gps_retry_at ? tr("Остановить") : tr("Запустить"), 'o');
        break;
    case READER:
        if (reader_sms)
            return;
        if (hist) {
            if (web_job==WEB_FILE) {action(tr("Отменить загрузку"),'r');return;}
            if (!web_large && web_hit()>=0) action(tr("Открыть"),'o');
            action(tr("Адрес или поиск"),'l');
            if (web_image_at(sel)>=0) action(tr("Скачать картинку"),'A');
            if (nr && !web_large) action(web_hit()>=0?tr("Скачать по ссылке"):tr("Скачать страницу"),'S');
            action(web_hit()>=0?tr("Копировать ссылку"):tr("Копировать адрес"),'c');
            action(web_mouse?tr("Скрыть мышь  0"):tr("Показать мышь  0"),'0');
            action(tr("Обновить"),'@');
            action(tr("Вниз на экран  #"),'#');
            action(tr("Вверх на экран  *"),'*');
            break;
        }
        action(tr("Вниз"), 'R');
        action(tr("Вверх"), 'L');
        break;
    case BLUETOOTH:
        if (bt_confirm || bt_job || bt_pair || bt_scanning)
            return;
        if (bt_online && bt_ready && !bt_audio) {
            if (sel >= 4)
                action(tr("Выбрать устройство"), 'o');
            action(tr("Поиск устройств"), 'S');
            action(bt_visible ? tr("Скрыть телефон") : tr("Видимость на 1 мин"), 'V');
            action(tr("Мои наушники"), 'H');
        }
        if (bt_audio)
            action(tr("Отключить аудио"), 'S');
        action(bt_online ? tr("Выключить") : tr("Включить"), 'P');
        break;
    case TODO_LIST:
        action(tr("Добавить  #"), '#');
        if (todos.size) {
            action(todos.rows[sel].done ? tr("Снять отметку") : tr("Выполнено"), 'o');
            action(tr("Изменить"), 'E');
            action(tr("Удалить дело"), 'X');
            if (todo_done()) action(tr("Убрать готовые  0"), '0');
        }
        break;
    case BOOK:
    case NOTEBOOK:
    case MSG:
        action(tr("Открыть"), 'o');
        action(page == BOOK  ? tr("Создать контакт")
               : page == MSG ? tr("Написать SMS")
                             : tr("Создать заметку"),
               '1');
        if (page == BOOK) {
            action(tr("Быстрый набор"),'q');
            action(tr("Перенос контактов"),'V');
        }
        break;
    case MEDIA:
    case APPS:
    case GALLERY:
    case NET:
    case ORG:
    case DEVELOPERS:
    case SETTINGS:
    case CAMERA:
    case RADIO:
    case LOG:
    case HISTORY:
    case DRAFTS:
    case INBOX:
    case SOUNDS:
    case BROWSER:
    case WIFI_PANEL:
    case PROFILES:
    case UI_LANGUAGE:
    case INPUT_LANGUAGE:
    case KEYBOARD_PREFS:
    case KEY_DELAY:
    case KEY_LOCK_DELAY:
    case DATE_TIME:
    case KEYPAD_LIGHT:
    case DISPLAY:
    case THEME:
    case PHOTO:
    case SIM_MENU:
    case SIM_NETWORK:
        action(tr("Выбрать"), 'o');
        if (page == ORG)
            action(torch_label(), '8');
        if (page == MEDIA)
            action(tr("FM-радио"), '7');
        if (page == MEDIA)
            action(tr("Музыка"), '3');
        if (page == MEDIA) action("Winamp", '8');
        if (page == MEDIA)
            action(tr("Диктофон"), '1');
        if (page == SETTINGS)
            action(tr("Звуки"), '6');
        if (page == SETTINGS)
            action(tr("Экран"), '7');
        if (page == WIFI_PANEL && !wifi_pid && sel >= 3 && sel < profile_count+3 && profile_ids[sel-3] >= 0)
            action(tr("Новый пароль"), 'W');
        if (page == BROWSER)
            action(tr("Ввести адрес"), '1');
        action(tr("В начало списка"), 'T');
        break;
    default:
        return;
    }
    action(tr("Назад"), 'r');
}
static int app_has_menu(void) {
    app_actions();
    if(action_count && task_supported() && page!=TASKS && page!=AUDIO)
        action(tr("Открытые приложения"),'j');
    if(action_count && shot_safe())action(tr("Снимок экрана"),'%');
    return action_count > 0;
}
static const char *marks[][24] = {{".", ",", "!", "?", ";", ":", "-", "_", "(", ")", "@",  "/",
                                   "+", "=", "*", "#", "%", "&", "<", ">", "$", "'", "\"", "\\"},
                                  {":)",  ":-)", ":D",  ";)", ":P",  "<3",  ":(",  ":'(",
                                   ":O",  ":|",  ":/",  ":*", ":-D", "XD",  "^_^", "o_O",
                                   "-_-", ":3",  ";-)", "8)", ">:(", ":-P", "=)",  "=D"}};
static const char *symbol_at(int i) {
    static const char *extra[] = {"|", "~", "^", "`", "[", "]", "{", "}",
                                  "/", "-", "_", ".", "$", "=", ":", ";",
                                  "!", "?", "*", "&", "<", ">", "(", ")"};
    if (page == SHELL && symbol_page == 2) return extra[i];
    return marks[symbol_page - 1][i];
}
static void symbols_draw(void) {
    header(symbol_page == 1 ? tr("Символы") : page == SHELL ? tr("Знаки Shell") : tr("Смайлы"), 0);
    for (int i = 0; i < 24; i++) {
        int x = 4 + (i % 4) * 58, y = 54 + (i / 4) * 38;
        if (i == symbol_sel)
            selection(x, y, 56, 36, 0);
        center(x + 28, y + 25, symbol_page == 1 ? 2 : 1, i == symbol_sel ? INK : WHITE,
               symbol_at(i));
    }
    soft(symbol_page == 1 ? (page == SHELL ? tr("Ещё") : tr("Смайлы")) : tr("Знаки"), tr("Встав."), tr("Назад"));
}
static void symbols_key(char k) {
    if (k == 'l' || k == '*' || k == '#')
        symbol_page = 3 - symbol_page;
    else if (k == 'o') {
        const char *add = symbol_at(symbol_sel);
        int n = 0;
        for (const char *q = entry; *q; glyph(0, &q))
            n++;
        size_t len = strlen(entry) + strlen(add);
        if (n + (int)strlen(add) <= (editing == 5   ? 63
                                     : editing == 2 ? 18
                                     : editing == 4 || editing == 7 ? 399 : 108) &&
            len < sizeof entry &&
            (editing != 2 || (len < sizeof tmpname && width(0, entry) + width(0, add) <= 215)))
            strcat(entry, add);
        symbol_page = 0;
        lastkey = -1;
    } else if (k == 'r' || k == 'e')
        symbol_page = 0;
    else
        symbol_sel =
            (symbol_sel + 24 + 4 * ((k == 'D') - (k == 'U')) + (k == 'R') - (k == 'L')) % 24;
}
static int panel_render(void) {
    if (phone_state || alerting) {
        panel_owner = -1;
        symbol_page = 0;
        return 0;
    }
    if (page != EDITOR && page != SHELL)
        symbol_page = 0;
    if (panel_owner != page)
        panel_owner = -1;
    if (!symbol_page && panel_owner < 0)
        return 0;
    memcpy(fb, theme == 4 ? nth_menu : paper, sizeof fb);
    if (symbol_page) {
        symbols_draw();
        return 1;
    }
    if (!app_has_menu()) {
        panel_owner = -1;
        return 0;
    }
    if (panel_sel >= action_count)
        panel_sel = 0;
    header(tr("Функции"), panel_sel + 1);
    int top = panel_sel > 5 ? panel_sel - 5 : 0;
    for (int i = top; i < action_count && i < top + 6; i++) {
        int y = 53 + (i - top) * 39;
        if (i == panel_sel)
            selection(3, y, 233, 38, 0);
        text(12, y + 25, width(1, action_text[i]) > 212 ? 0 : 1, i == panel_sel ? INK : WHITE,
             action_text[i]);
    }
    soft(tr("Выбрать"), "OK", tr("Назад"));
    return 1;
}
static int panel_key(char *key) {
    char k = *key;
    if (page != EDITOR && page != SHELL)
        symbol_page = 0;
    if (symbol_page) {
        symbols_key(k);
        return 1;
    }
    if (panel_owner != page)
        panel_owner = -1;
    if (panel_owner < 0) {
        if (k != 'l' || !app_has_menu())
            return 0;
        panel_owner = page;
        panel_sel = 0;
        lastkey = -1;
        return 1;
    }
    if (!app_has_menu()) {
        panel_owner = -1;
        return 1;
    }
    if (k == 'r' || k == 'e') {
        panel_owner = -1;
        return k != 'e';
    }
    if (strchr("UDLR", k)) {
        panel_sel = (panel_sel + action_count + ((k == 'D' || k == 'R') ? 1 : -1)) % action_count;
        return 1;
    }
    if (k >= '1' && k <= '9' && k - '1' < action_count)
        panel_sel = k - '1';
    else if (k != 'l' && k != 'o')
        return 1;
    panel_owner = -1;
    if (panel_sel >= action_count)
        return 1;
    k = action_key[panel_sel];
    if(k=='j'){task_open();return 1;}
    if(k=='J' && page==TASKS){task_drop(sel);return 1;}
    if(k=='V' && page==BOOK){go(TRANSFER);return 1;}
    if(k=='%'){if(physical_key)shot_request();return 1;}
    if(k=='c' && page==CHROMIUM){clip_copy(chrome_url);return 1;}
    if(k=='c' && page==READER && hist){
        int hit=web_hit();clip_copy(hit>=0?urls[hit]:history[hist-1]);return 1;
    }
    if(page==EDITOR && editing!=5 && editing!=8 && editing!=10 && !(editing==7 && client_mode=='B')){
        if(editing==9 && client_id==0 && client_mode=='T' && physical_key){
            if(k=='F'){browse(17);return 1;}
            if(k=='A'){reply_detach();return 1;}
        }
        if(k=='c'||k=='x'){
            clip_copy(entry);
            if(k=='x')explicit_bzero(entry,sizeof entry);
            return 1;
        }
        if(k=='p'){clip_paste();return 1;}
        if(k=='z'){clip_clear();info(tr("Буфер очищен"));return 1;}
    }
    if (k == 'q' && page == BOOK) {
        go(SPEED_KEYS);
        return 1;
    }
    if (k == 'T') {
        sel = 0;
        return 1;
    }
    if (k == '!') {
        if(page==EDITOR && editing==10){client_close();back();}
        explicit_bzero(entry, sizeof entry);
        back();
        return 1;
    }
    if((page==SLEEP_STYLE || page==INTRO_STYLE) && k=='v'){style_preview();return 1;}
    if((page==IMAGE || page==FILES) && (k=='W' || k=='z' || k=='b')){
        wall_set(page==IMAGE && depth?stack[depth-1][1]:sel,
                 k=='W' ? DESKTOP_PAPER : k=='z' ? SLEEP_PAPER : BOOT_PAPER);
        return 1;
    }
    if(page==APP_LIBRARY && k=='I'){go(APP_CATALOG);return 1;}
    if(page==APP_LIBRARY && k=='X' && sel<count-3){
        pkg_selected=pkg_rows[sel];go(APP_REMOVE);sel=1;return 1;
    }
    if(page==FILES && k=='A'){back();browse(13);return 1;}
    if(page==FILES && k=='I'){install_selected();return 1;}
    if (page == FILES && k == 'X') {
        begin_file_delete();
        return 1;
    }
    if (page == FILES && k == 'N') {
        if (nf && !folder[sel] && ends(files[sel], ".jar")) open_selected(1);
        return 1;
    }
    if (page == FILES && (k == 'J' || k == 'K')) {
        if (nf && !folder[sel] && ends(files[sel], ".mp3") &&
            snprintf(selected_ring, sizeof selected_ring, "%s/%s", path, files[sel]) < (int)sizeof selected_ring) {
            import_sms = k == 'K';
            go(PICK_RING);
        }
        return 1;
    }
    if (page == WIFI_PANEL && k == 'W') {
        if (physical_key && real && sel >= 3 && sel < profile_count+3 && !wifi_pid) {
            wifi_replace = profile_ids[sel-3];
            copy_text(wifi_choice, sizeof wifi_choice, wifi_ssid[sel-3]);
            wifi_open = 0;
            edit(5);
            mode = 2;
        }
        return 1;
    }
    if (page==FILES && (k=='M' || k=='C')) {
        clear_file_marks();
        if (k=='M') for (int i=0;i<nf;i++) {
            if (folder[i]) continue;
            file_mark[i]=1;
            marked_count++;
        }
        return 1;
    }
    if (k == 'B') {
        if (!physical_key || !real || !nf) return 1;
        if (!bt_collect()) {
            info(tr("Неверное имя"));
            return 1;
        }
        go(BLUETOOTH);
        bt_poll();
        if (!bt_online)
            bt_input('o', 0);
        return 1;
    }
    if (page == BLUETOOTH && strchr("SVHP", k)) {
        sel = k == 'S' ? 1 : k == 'V' ? 2 : k == 'H' ? 3 : 0;
        k = 'o';
    }
    *key = k;
    return 0;
}
