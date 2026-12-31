// The MTK driver keeps this signal high across gadget detach/attach.
static const char *usb_online = "/sys/class/power_supply/usb/online";
static int usb_present = -1, usb_pending, usb_reset, usb_cleaning;

static int usb_start(const char *mode, int save_choice) {
    usb_worker = fork();
    if (usb_worker < 0) {
        usb_worker = 0;
        return 0;
    }
    if (!usb_worker) {
        execl("/etc/usb-mode", "usb-mode", mode, save_choice ? "save" : NULL, (char *)0);
        _exit(127);
    }
    usb_cleaning = !save_choice;
    return 1;
}

static void usb_done(int status) {
    usb_worker = 0;
    if (usb_cleaning) {
        usb_cleaning = 0;
        usb_reset = status != 0;
    } else if (page == USB_PANEL && !usb_reset) {
        if (status)
            info(tr("Не удалось сменить режим USB"));
        else if (usb_popup)
            back();
    }
}

static void usb_select(void) {
    if (!real || !physical_key || usb_worker || usb_reset || !access("/run/usb-busy", F_OK))
        return;
    if (sel == 4) {
        go(ADB_FORGET);
        return;
    }
    if (usb_modes[sel] != 3 && readnum(usb_online, -1) == 0) {
        info(tr("Подключите USB-кабель"));
        return;
    }
    if (usb_mode == usb_modes[sel] && usb_mode != 3 &&
        (usb_mode != 1 || !access("/run/mtp-root/dev/ffs-mtp/ep3", F_OK)) &&
        (usb_mode != 4 || !access("/dev/usb-ffs/adb/ep2", F_OK)))
        return;
    if (!usb_start(usb_names[sel], 1))
        info(tr("Ошибка запуска USB"));
}

static int usb_can_prompt(void) {
    if (booting || phone_state || alerting || worker || jpid || (audio_pid && !music_active()) || cam_pid || call_pending)
        return 0;
    switch (page) {
    case LOCK: case FM_PANEL: case GPS_PANEL: case ADB_TRUST: case ADB_FORGET: case VIEWFINDER: case JAVA: case AUDIO: case DEVICE_ID: case RESTART: case POWER_OFF: case POWER_MENU:
    case FILE_DELETE: case REMOVE: case SMS_WAIT: case SMS_CONFIRM: case USSD_WAIT: case USSD_CHECK:
    case DIAL_CONFIRM: case STK_CONFIRM: case STK_MENU: case BT_PAIR:
    case CHROME_CONFIRM: case CHROMIUM: case CT_APP: case SHELL: case SHELL_CONFIRM: case EDITOR: case NUMBER: case SMS_TO:
        return 0;
    default:
        return 1;
    }
}

static int usb_event(int online, int held) {
    int changed = 0;
    if (online < 0)
        return 0;
    if (online != usb_present) {
        int first = usb_present < 0;
        int active = readnum("/run/usb-mode", 0);
        int data = active == 1 || active == 2 || active == 4;
        usb_present = online;
        // A live UI reload must preserve an already selected session.
        usb_pending = online && !(first && data);
        if (!online) {
            if (usb_popup && page == USB_PANEL)
                back();
            usb_reset = data || usb_worker || !access("/run/usb-busy", F_OK);
        } else if (usb_pending && page == LOCK) {
            sleeping = dim = 0;
            last_input = tick;
            led(brightness);
        }
        changed = 1;
    }
    if (usb_worker || !access("/run/usb-busy", F_OK))
        return changed;
    if (usb_reset) {
        if (real && !usb_start("charge", 0))
            return changed;
        if (!real)
            usb_reset = 0;
        return 1;
    }
    if (!usb_pending || held || !usb_can_prompt())
        return changed;
    usb_pending = 0;
    sleeping = dim = 0;
    last_input = pulse = tick;
    led(brightness);
    if (page != USB_PANEL) {
        go(USB_PANEL);
        usb_popup = 1;
        FILE *f = fopen("/run/phone/.usb-mode", "r");
        if (f) {
            char mode_name[16];
            if (fscanf(f, "%15s", mode_name) == 1)
                for (unsigned i = 0; i < sizeof usb_names / sizeof *usb_names; i++)
                    if (!strcmp(mode_name, usb_names[i]))
                        sel = i;
            fclose(f);
        }
    }
    return 1;
}

// Request IDs bind each answer to a single handshake, including after a timeout.
static char adb_answered[33];
static int adb_poll(void) {
    if (page == ADB_TRUST) {
        if (usb_present && !access("/run/adb-request", F_OK))
            return 0;
        back();
        return 1;
    }
    if (!usb_present || usb_pending || usb_worker || usb_reset || !usb_can_prompt() ||
        access("/run/adb-request", F_OK) || readnum("/run/usb-mode", 0) != 4)
        return 0;
    FILE *f = fopen("/run/adb-request", "r");
    if (!f) return 0;
    int valid = fscanf(f, "%32[0-9A-F] %64[0-9A-F]", adb_request, adb_hash) == 2 &&
                strlen(adb_request) == 32 && strlen(adb_hash) == 64;
    fclose(f);
    if (!valid || !strcmp(adb_answered, adb_request)) return 0;
    go(ADB_TRUST);
    sleeping = dim = 0;
    last_input = tick;
    led(brightness);
    return 1;
}
static void adb_key(char k, int delta) {
    if (!physical_key || !real)
        return;
    if (page == ADB_FORGET) {
        if (k == 'o') {
            int ok = !unlink("/run/phone/.adb-trusted") || errno == ENOENT;
            back();
            info(ok ? tr("Доверие сброшено") : tr("Ошибка удаления"));
        } else if (k == 'e' || k == 'r')
            back();
        return;
    }
    if (delta) {
        sel = (sel + delta + 3) % 3;
        return;
    }
    if (k != 'o' && k != 'r' && k != 'e')
        return;
    memcpy(adb_answered, adb_request, sizeof adb_answered);
    char action = k == 'o' ? "NYS"[sel] : 'N';
    if (readnum(usb_online, 0) != 1 || readnum("/run/usb-mode", 0) != 4)
        action = 'N';
    FILE *f = fopen("/run/adb-reply.tmp", "w");
    if (f) {
        fprintf(f, "%s %c\n", adb_request, action);
        if (!fclose(f))
            rename("/run/adb-reply.tmp", "/run/adb-reply");
    }
    back();
}
