static void bt_input(char k, int delta) {
    if (bt_job) {
        if (k == 'l' && bt_job == 2)
            bt_send('M');
        else if (k == 'o' && bt_job == 2)
            bt_send('Y');
        else if (k == 'r' || k == 'e')
            bt_send(bt_job == 2 ? 'N' : 'X');
        return;
    }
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
        if ((k == 'o' || k == 'l') && physical_key) {
            back();
            int i = sel - 4;
            if (i < 0 || i >= bt_count)
                return;
            if (bt_sending() && bt_saved[i]) {
                if (k != 'o')
                    return;
                FILE *f = fopen("/run/bt-outbox.new", "w");
                if (!f) {
                    info(tr("Ошибка передачи"));
                    return;
                }
                int ok = 1;
                for (int j = 0; j < bt_files; j++)
                    if (fprintf(f, "%s\n", bt_out[j]) < 0)
                        ok = 0;
                if (fclose(f) || !ok || rename("/run/bt-outbox.new", "/run/bt-outbox")) {
                    unlink("/run/bt-outbox.new");
                    info(tr("Ошибка передачи"));
                    return;
                }
                if (!bt_send(160 + i)) {
                    unlink("/run/bt-outbox");
                    info(tr("Bluetooth недоступен"));
                    return;
                }
                bt_files = 0;
                clear_file_marks();
            } else
                bt_send((k == 'l' ? 'A' : 128) + i);
        }
        return;
    }
    int count = bt_audio ? 2 : bt_ready ? bt_count + 4 : 1;
    sel = (sel + delta + count) % count;
    if (k != 'o' || !physical_key || !real)
        return;
    if (!sel) {
        if (bt_online) {
            bt_send('q');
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
            execl("/usr/bin/ctbt-start", "ctbt-start", (char *)0);
            _exit(127);
        }
        if (p < 0)
            info(tr("Ошибка Bluetooth"));
        else
            copy_text(bt_msg, sizeof bt_msg, tr("Запуск…"));
    } else if (bt_audio) {
        bt_send('x');
    } else if (!bt_pair && !bt_scanning) {
        if (sel == 1)
            bt_send('s');
        else if (sel == 2)
            bt_send('v');
        else if (sel == 3)
            bt_send('z');
        else
            go(BT_PAIR);
    }
}
