static void bt_input(char k, int delta) {
    if (bt_confirm) {
        if (k == 'o')
            bt_send('y');
        else if (k == 'r' || k == 'e')
            bt_send('n');
        return;
    }
    if (k == 'e') {
        home();
        return;
    }
    if (k == 'r') {
        back();
        return;
    }
    if (page == BT_PAIR) {
        if (k == 'o' && physical_key) {
            back();
            if (sel >= 3 && sel - 3 < bt_count)
                bt_send('A' + sel - 3);
        }
        return;
    }
    int count = bt_ready ? bt_count + 3 : 1;
    sel = (sel + delta + count) % count;
    if (k != 'o' || !physical_key || !real)
        return;
    if (!sel) {
        if (bt_online) {
            bt_send('q');
            return;
        }
        if (access("/run/persistent", F_OK)) {
            info("Нужна память userdata");
            return;
        }
        pid_t p = fork();
        if (p == 0) {
            int out = open("/run/bt.log", O_CREAT | O_TRUNC | O_WRONLY, 0600);
            if (out >= 0) {
                dup2(out, 1);
                dup2(out, 2);
                close(out);
            }
            execl("/usr/bin/ctbt", "ctbt", (char *)0);
            _exit(127);
        }
        if (p < 0)
            info("Ошибка Bluetooth");
        else
            strcpy(bt_msg, "Запуск…");
    } else if (!bt_pair && !bt_scanning) {
        if (sel == 1)
            bt_send('s');
        else if (sel == 2)
            bt_send('v');
        else
            go(BT_PAIR);
    }
}
