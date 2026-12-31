static void storage_info(void) {
    struct statvfs space;
    if (!real || statvfs("/run/phone", &space)) {
        info(tr("Память недоступна"));
        return;
    }
    if (!access("/run/system-ready", F_OK)) {
        const char *dirs[] = {"/run/phone", "/run/internal", "/run/card"};
        const char *ready[] = {"/run/persistent", "/run/internal-ready", "/run/card-ready"};
        char lines[3][48], summary[200];
        for (int i = 0; i < 3; i++) {
            if (access(ready[i], F_OK) || statvfs(dirs[i], &space))
                copy_text(lines[i], sizeof lines[i], tr("нет диска"));
            else
                snprintf(lines[i], sizeof lines[i], "%llu / %llu",
                         (unsigned long long)space.f_bavail * space.f_frsize >> 20,
                         (unsigned long long)space.f_blocks * space.f_frsize >> 20);
        }
        snprintf(summary, sizeof summary, tr("Свободно / всего, МБ\nC: %s\nE: %s\nF: %s"),
                 lines[0], lines[1], lines[2]);
        info(summary);
        return;
    }
    char b[200];
    unsigned long long avail = (unsigned long long)space.f_bavail * space.f_frsize >> 20;
    char card[64];
    copy_text(card, sizeof card, tr("SD: не подключена"));
    if (!access("/run/card-ready", F_OK) && !statvfs("/run/card", &space))
        snprintf(card, sizeof card, tr("SD: %llu МБ"),
                 (unsigned long long)space.f_bavail * space.f_frsize >> 20);
    snprintf(b, sizeof b, tr("Свободная память\n%s: %llu МБ\n%s\nКонтакты %d/64\nЗаметки %d/24"),
             !access("/run/persistent", F_OK) ? tr("Телефон") : "RAM", avail, card, nc, nn);
    info(b);
}
static void compose_to(const char *s) {
    if (!sms_number(s)) {
        info(tr("Нет номера телефона"));
        return;
    }
    edit(0);
    snprintf(prefill, sizeof prefill, "%.16s", s);
}
static void record_action(void) {
    int action = sel, origin = page;
    back();
    if (origin == CONTACT_ACTION) {
        if (!action)
            compose_to(numbers[chosen]);
        else if (action == 1) {
            *number = 0;
            edit(2);
            replace_entry = chosen;
            copy_text(entry, sizeof entry, names[chosen]);
        } else {
            remove_type = 1;
            go(REMOVE);
        }
    } else if (origin == ENTRY_ACTION) {
        if (!action) {
            edit(viewtype);
            replace_entry = chosen;
            copy_text(entry, sizeof entry, viewtype ? notes[chosen] : drafts[chosen]);
        } else {
            remove_type = viewtype ? 2 : 3;
            go(REMOVE);
        }
    } else if (action == 3) {
        remove_type = 4;
        go(REMOVE);
    } else if (!(action==0 ? sms_number(mail_from) : voice_number(mail_from)))
        info(tr("Нет номера телефона"));
    else if (action == 0)
        compose_to(mail_from);
    else if (action == 1) {
        if (copy_text(outgoing, sizeof outgoing, mail_from)) go(DIAL_CONFIRM);
        else info(tr("Номер не помещается"));
    } else {
        if (copy_text(number, sizeof number, mail_from)) edit(2);
        else info(tr("Номер не помещается"));
    }
}
static void remove_record(void) {
    if (remove_type == 4) {
        if (mail_delete(&inbox[opened_mail])) {
            back();
            info(tr("Ошибка удаления"));
            return;
        }
        mail_list();
    } else if (remove_type == 1) {
        if (chosen < 0 || chosen >= nc)
            return;
        for (int i=0; i<9; i++) {
            if (speed_contact[i]==chosen+1) speed_contact[i]=0;
            else if (speed_contact[i]>chosen+1) speed_contact[i]--;
        }
        --nc;
        memmove(names + chosen, names + chosen + 1, (nc - chosen) * sizeof *names);
        memmove(numbers + chosen, numbers + chosen + 1, (nc - chosen) * sizeof *numbers);
    } else {
        int *n = remove_type == 2 ? &nn : &nd;
        char (*list)[400] = remove_type == 2 ? notes : drafts;
        if (chosen < 0 || chosen >= *n)
            return;
        --*n;
        memmove(list + chosen, list + chosen + 1, (*n - chosen) * sizeof *list);
    }
    save();
    back();
    back();
    items();
    if (sel >= count)
        sel = count ? count - 1 : 0;
}
static void set_mp3(void) {
    const char *tmp = "/run/phone/.ring.new";
    int src = open(selected_ring, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    struct stat st;
    if (src < 0 || fstat(src, &st) || !S_ISREG(st.st_mode) || st.st_size > (16 << 20)) {
        if (src >= 0) close(src);
        back();
        info(tr("Файл недоступен или больше 16 МБ"));
        return;
    }
    int dst = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600);
    char b[8192];
    int ok = src >= 0 && dst >= 0;
    size_t written = 0;
    while (ok) {
        ssize_t n = read(src, b, sizeof b);
        if (n == 0)
            break;
        if (n < 0 || written + n > 16 * 1024 * 1024 || write(dst, b, n) != n) {
            ok = 0;
            break;
        }
        written += n;
    }
    if (src >= 0)
        close(src);
    if (dst >= 0) {
        if (fsync(dst))
            ok = 0;
        if (close(dst))
            ok = 0;
    }
    back();
    if (ok && written) {
        pid_t probe = fork();
        if (!probe) {
            alarm(3);
            execl("/usr/bin/chime", "chime", "--probe", tmp, (char *)0);
            _exit(127);
        }
        int status;
        if (probe < 0 || waitpid(probe, &status, 0) != probe || status) {
            unlink(tmp);
            info(tr("Не удалось прочитать MP3"));
            return;
        }
    }
    if (!ok || !written || rename(tmp, clips[3 + import_sms])) {
        unlink(tmp);
        info(tr("Ошибка копирования"));
        return;
    }
    if (import_sms) sms_tone = 3;
    else ringtone = 3;
    save();
    if (kind == 4) back();
    if (page == RING_LIST || page == SMS_LIST) sel = 3;
    info(import_sms ? tr("Сигнал SMS сохранён") : tr("Мелодия сохранена"));
}
