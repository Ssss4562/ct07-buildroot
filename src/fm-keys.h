static void fm_key(char k) {
    if (fm_menu) {
        int count = fm_rows();
        if (k == 'e') {
            fm_menu = fm_sel = 0;
            home();
            return;
        }
        if (k == 'r') {
            fm_menu = fm_menu == FM_OPTIONS ? 0 : FM_OPTIONS;
            fm_sel = 0;
            return;
        }
        if (k == 'U' || k == 'D' || k == 'L' || k == 'R') {
            fm_sel = (fm_sel + count + ((k == 'U' || k == 'L') ? -1 : 1)) % count;
            return;
        }
        if (k >= '1' && k <= '9' && k - '1' < count)
            fm_sel = k - '1';
        else if (k != 'o' && k != 'l')
            return;
        int choice = fm_sel, menu = fm_menu;
        fm_sel = fm_menu = 0;
        fm_note = NULL;
        if (menu == FM_SLEEP) {
            fm_until = choice ? tick + 60000LL * fm_minutes[choice] : 0;
            return;
        }
        if (menu == FM_STORE) {
            fm_slots[choice] = radio_fm.freq;
            fm_store();
            fm_notify(tr("Частота сохранена"));
            return;
        }
        if (menu == FM_STATIONS || menu == FM_FAVORITES) {
            int f = menu == FM_STATIONS ? fm_list[choice] : fm_slots[choice];
            if (!f) {
                fm_notify(tr("Пусто"));
                return;
            }
            if (radio_fm.recording) {
                fm_notify(tr("Остановите запись"));
                return;
            }
            if (fm_fd >= 0)
                fm_command(f);
            else {
                radio_fm.freq = f;
                fm_start(0);
            }
            return;
        }
        switch (choice) {
        case 0:
            if (!fm_ready) {
                fm_start(0);
                return;
            }
            if (!wired_headphones)
                fm_notify(tr("Вставьте наушники"));
            else
                fm_command(FM_OUTPUT);
            return;
        case 1:
            if (!fm_ready) {
                fm_notify(tr("Сначала включите FM"));
                return;
            }
            if (physical_key)
                fm_command(radio_fm.recording ? FM_END_RECORD : FM_RECORD);
            return;
        case 2:
            if (!fm_ready) {
                fm_notify(tr("Сначала включите FM"));
                return;
            }
            fm_menu = FM_SLEEP;
            return;
        case 3:
            if (!fm_n)
                fm_notify(tr("Список пуст"));
            else
                fm_menu = FM_STATIONS;
            return;
        case 4:
            k = '0';
            break;
        case 5:
            fm_menu = FM_STORE;
            return;
        case 6:
            fm_menu = FM_FAVORITES;
            return;
        case 7:
            k = 'o';
            break;
        case 8:
            fm_stop();
            if (real)
                browse(6);
            return;
        }
    }
    if (k == 'e' || k == 'r') {
        if (k == 'e')
            home();
        else
            back();
        return;
    }
    if (radio_fm.seeking) {
        if (k == 'o' || k == '0' || k == 'l')
            fm_command(FM_CANCEL);
        return;
    }
    if (k == 'l') {
        fm_menu = FM_OPTIONS;
        fm_sel = 0;
        return;
    }
    if (k == 'o' || (k == '0' && fm_fd < 0)) {
        if (fm_fd >= 0)
            fm_stop();
        else
            fm_start(k == '0');
        return;
    }
    if (k == 'g') {
        fm_menu = FM_OPTIONS;
        fm_sel = 0;
        return;
    }
    int cmd = 0;
    if (k == 'U' || k == 'D') {
        int vol = radio_fm.level + (k == 'U' ? 1 : -1);
        if (vol >= 1 && vol <= 5)
            cmd = vol;
    } else if (radio_fm.recording) {
        fm_notify(tr("Остановите запись"));
        return;
    } else if (k >= '1' && k <= '9')
        cmd = fm_slots[k - '1'];
    else if (k == 'L' || k == 'R')
        cmd = fm_step(radio_fm.freq, k == 'R' ? 1 : -1);
    else if (k == '#' || k == '*')
        cmd = fm_neighbor(k == '#' ? 1 : -1);
    else if (k == '0')
        cmd = FM_SCAN;
    if (!cmd)
        return;
    if (fm_fd >= 0)
        fm_command(cmd);
    else if (fm_valid(cmd))
        radio_fm.freq = cmd;
    else if (cmd >= 1 && cmd <= 5)
        radio_fm.level = cmd;
    else if (cmd == FM_NEXT || cmd == FM_PREV)
        fm_start(1);
}
