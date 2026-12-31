#include "wifi.h"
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
             *ip    ? tr("Подключено")
             : wifi ? tr("Получение IP")
                    : tr("Нет сети"),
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
        info(tr("Идёт подключение"));
        return;
    }
    if (action == 2) {
        wifi_scan();
        sel = 2;
        return;
    }
    if (wifi_pid)
        return;
    if (action == 0) {
        if (wifi)
            wifi_run("off", -1);
        else if (!profile_count || profile_ids[0] < 0) {
            if (profile_count)
                sel = 3;
            else
                wifi_scan();
            info(tr("Выберите сеть из списка"));
        } else
            wifi_run("auto", -1);
        return;
    }
    int i = action - 3;
    if (i < 0 || i >= profile_count)
        return;
    if (profile_ids[i] >= 0) {
        wifi_run("saved", profile_ids[i]);
        return;
    }
    if (wifi_auth[i] == 2) {
        info(tr("Тип защиты не поддерживается"));
        return;
    }
    copy_text(wifi_choice, sizeof wifi_choice, wifi_ssid[i]);
    wifi_replace = -1;
    wifi_open = !wifi_auth[i];
    if (wifi_open)
        wifi_join_new();
    else {
        edit(5);
        mode = 2;
    }
}
static void wifi_done(int code) {
    wifi_pid = 0;
    stats();
    if (page != WIFI_PANEL)
        return;
    wifi_list();
    if (sel >= profile_count + 3)
        sel = 2;
    if (code) {
        info(code == 4   ? tr("Нет соединения. Проверьте пароль и сигнал.")
             : code == 5 ? tr("Сеть не выдала IP")
             : code == 3 ? tr("Выберите сеть из списка")
             : code == 6 ? tr("Идёт подключение")
                         : tr("Ошибка Wi-Fi"));
    } else if (wifi_starting)
        wifi_scan();
    else if (wifi_leaving)
        info(tr("Wi-Fi отключён"));
    else
        wifi_details();
}
static void slot_info(int slot) {
    if (real)
        cellular();
    const struct sim_slot *s = &slots[slot - 1];
    char signal[48];
    copy_text(signal, sizeof signal, tr("Сигнал неизвестен"));
    if (s->csq >= 0 && s->csq <= 31)
        snprintf(signal, sizeof signal, tr("Сигнал %d dBm"), s->csq * 2 - 113);
    char detail[240];
    snprintf(detail, sizeof detail, "SIM%d  %s\n%s\n%s\n%s", slot, card_name(s->card),
             s->reg == 1   ? tr("Домашняя сеть")
             : s->reg == 5 ? tr("Роуминг")
                           : s->network,
             s->online ? s->network : "", signal);
    info(detail);
}
