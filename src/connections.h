static char wifi_profiles[12][80];
static int profile_count, profile_ids[12];
static void wifi_list(void) {
    profile_count = 0;
    if (!real)
        return;
    FILE *f = popen("wpa_cli -i wlan0 list_networks 2>/dev/null", "r");
    if (!f)
        return;
    char line[512];
    while (profile_count < 12 && fgets(line, sizeof line, f)) {
        char *end;
        long id = strtol(line, &end, 10);
        if (end == line || *end != '\t' || id < 0 || id > 65535)
            continue;
        char *ssid = end + 1;
        char *tab = strchr(ssid, '\t');
        if (!tab || tab == ssid)
            continue;
        *tab++ = 0;
        snprintf(wifi_profiles[profile_count], 80, "%s%.64s", strstr(tab, "[CURRENT]") ? "* " : "",
                 ssid);
        profile_ids[profile_count++] = id;
    }
    pclose(f);
}
static void wifi_details(void) {
    char ssid[68] = "", ip[24] = "", line[192];
    FILE *f = real ? popen("wpa_cli -i wlan0 status 2>/dev/null", "r") : NULL;
    if (f) {
        while (fgets(line, sizeof line, f)) {
            line[strcspn(line, "\r\n")] = 0;
            if (!strncmp(line, "ssid=", 5))
                snprintf(ssid, sizeof ssid, "%.64s", line + 5);
            if (!strncmp(line, "ip_address=", 11))
                snprintf(ip, sizeof ip, "%.20s", line + 11);
        }
        pclose(f);
    }
    snprintf(statusline, sizeof statusline, "Wi-Fi  %s\n%s\n%s\nSIM1  %.28s",
             *ip    ? "Подключено"
             : wifi ? "Получение IP"
                    : "Нет сети",
             ssid, ip, slots[0].network);
    info(statusline);
}
static void wifi_action(int action) {
    if (action == 1) {
        wifi_details();
        return;
    }
    if (!physical_key || !real)
        return;
    if (!access("/run/joining", F_OK)) {
        info("Идёт подключение");
        return;
    }
    if (action == 2) {
        wifi_list();
        sel = 0;
        return;
    }
    int id = action >= 3 && action - 3 < profile_count ? profile_ids[action - 3] : -1;
    pid_t p = fork();
    if (p < 0) {
        info("Ошибка запуска");
        return;
    }
    if (!p) {
        if (!action && wifi) {
            system("wpa_cli -i wlan0 disconnect >/dev/null && ip addr flush dev wlan0");
            _exit(0);
        }
        if (id >= 0) {
            char cmd[96];
            snprintf(cmd, sizeof cmd, "wpa_cli -i wlan0 select_network %d >/dev/null", id);
            if (system(cmd))
                _exit(1);
        } else
            system("wpa_cli -i wlan0 enable_network all >/dev/null 2>&1; wpa_cli -i wlan0 "
                   "reconnect >/dev/null 2>&1");
        execl("/etc/connect", "connect", (char *)0);
        _exit(127);
    }
    info(!action && wifi ? "Отключение Wi-Fi…" : "Подключение Wi-Fi…");
}
static void slot_info(int slot) {
    if (real)
        cellular();
    const struct sim_slot *s = &slots[slot - 1];
    char signal[48] = "Сигнал неизвестен";
    if (s->csq >= 0 && s->csq <= 31)
        snprintf(signal, sizeof signal, "Сигнал %d dBm", s->csq * 2 - 113);
    char detail[240];
    snprintf(detail, sizeof detail, "SIM%d  %s\n%s\n%s\n%s", slot, card_name(s->card),
             s->reg == 1 ? "Домашняя сеть" : s->reg == 5 ? "Роуминг" : s->network,
             s->online ? s->network : "", signal);
    info(detail);
}
