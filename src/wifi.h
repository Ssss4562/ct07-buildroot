#include <sys/socket.h>
#include <sys/un.h>
static void edit(int);
static char wifi_profiles[32][96], wifi_ssid[32][130], wifi_choice[130];
static int profile_count, profile_ids[32], wifi_auth[32], wifi_open;
static int64_t wifi_scanned;
static pid_t wifi_pid;
static int wifi_starting, wifi_leaving, wifi_replace = -1;
static void wifi_run(const char *op, int id) {
    if (wifi_pid)
        return;
    wifi_starting = !strcmp(op, "init");
    wifi_leaving = !strcmp(op, "off");
    wifi_pid = fork();
    if (!wifi_pid) {
        char n[16], old[16];
        snprintf(n, sizeof n, "%d", id);
        snprintf(old, sizeof old, "%d", wifi_replace);
        execl("/usr/bin/ct07-connect", "ct07-connect", op, id < 0 ? NULL : n, old, (char *)0);
        _exit(127);
    }
    if (wifi_pid < 0) {
        wifi_pid = 0;
        info(tr("Ошибка запуска"));
    }
}
static int wifi_request(const char *cmd, char *out, size_t size, int wait_ms) {
    struct sockaddr_un here = {.sun_family = AF_UNIX}, peer = {.sun_family = AF_UNIX};
    int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return 0;
    snprintf(here.sun_path, sizeof here.sun_path, "/run/ct07-wpa.%ld", (long)getpid());
    copy_text(peer.sun_path, sizeof peer.sun_path, "/run/wpa_supplicant/wlan0");
    unlink(here.sun_path);
    struct pollfd poller = {fd, POLLIN, 0};
    ssize_t n = -1;
    if (!bind(fd, (void *)&here, sizeof here) && !connect(fd, (void *)&peer, sizeof peer) &&
        send(fd, cmd, strlen(cmd), 0) >= 0 && poll(&poller, 1, wait_ms) > 0)
        n = recv(fd, out, size - 1, 0);
    close(fd);
    unlink(here.sun_path);
    if (n <= 0)
        return 0;
    out[n] = 0;
    return strncmp(out, "FAIL", 4) != 0;
}
static int wifi_command(const char *cmd, char *out, size_t size) {
    return wifi_request(cmd,out,size,440);
}
static void wifi_list(void) {
    profile_count = 0;
    if (!real)
        return;
    char data[16384];
    for (int pass = 0; pass < 2; pass++) {
        if (!wifi_command(pass ? "SCAN_RESULTS" : "LIST_NETWORKS", data, sizeof data))
            continue;
        char *lines = data;
        strsep(&lines, "\n");
        while (lines && profile_count < 32) {
            char *line = strsep(&lines, "\n"), *a = strsep(&line, "\t"), *b = strsep(&line, "\t");
            char *c = strsep(&line, "\t"), *d = strsep(&line, "\t");
            if (!b || !c || !d)
                continue;
            const char *name = pass ? line : b;
            if (!name || !*name || strlen(name) >= sizeof wifi_ssid[0])
                continue;
            int i = 0;
            while (i < profile_count && strcmp(name, wifi_ssid[i]))
                i++;
            if (i < profile_count)
                continue;
            if (!copy_text(wifi_ssid[i], sizeof wifi_ssid[i], name)) continue;
            profile_ids[i] = pass ? -1 : atoi(a);
            wifi_auth[i] = strstr(d, "PSK") ? 1
                           : (strstr(d, "WPA") || strstr(d, "WEP") || strstr(d, "SAE") ||
                              strstr(d, "RSN") || strstr(d, "OWE"))
                               ? 2
                               : 0;
            const char *prefix = !pass          ? (strstr(d, "CURRENT") ? "* " : "+ ")
                                 : wifi_auth[i] ? "# "
                                                : "";
            snprintf(wifi_profiles[i], sizeof wifi_profiles[i], "%s%.80s", prefix, name);
            profile_count++;
        }
    }
}
static void wifi_scan(void) {
    char reply[64] = {0};
    if (real && !wifi_command("PING", reply, sizeof reply)) {
        if (!access("/run/joining", F_OK))
            wifi_scanned = tick + 1200;
        else
            wifi_run("init", -1);
        return;
    }
    if (real && (wifi_command("SCAN", reply, sizeof reply) || !strncmp(reply, "FAIL-BUSY", 9)))
        wifi_scanned = tick + 3200;
    else if (real)
        info(tr("Wi-Fi недоступен"));
}
static int wifi_add(const char *password) {
    char cmd[256], reply[96], hex[65] = {0};
    int len = 0;
    for (const char *s = wifi_choice; *s;) {
        if (len >= 32)
            return -1;
        unsigned char ch = *s++;
        if (ch == '\\') {
            if (!*s)
                return -1;
            ch = *s++;
            if (ch == 'x') {
                unsigned v;
                if (!s[0] || !s[1] || sscanf(s, "%2x", &v) != 1)
                    return -1;
                ch = v;
                s += 2;
            } else if (ch == 'n')
                ch = '\n';
            else if (ch == 'r')
                ch = '\r';
            else if (ch == 't')
                ch = '\t';
        }
        snprintf(hex + 2 * len++, 3, "%02x", ch);
    }
    if (!len || !wifi_command("ADD_NETWORK", reply, sizeof reply))
        return -1;
    char *end;
    long id = strtol(reply, &end, 10);
    if (end == reply || id < 0 || id > 65535)
        return -1;
    snprintf(cmd, sizeof cmd, "SET_NETWORK %ld ssid %s", id, hex);
    if (!wifi_command(cmd, reply, sizeof reply))
        goto error;
    if (password)
        snprintf(cmd, sizeof cmd, "SET_NETWORK %ld psk \"%.63s\"", id, password);
    else
        snprintf(cmd, sizeof cmd, "SET_NETWORK %ld key_mgmt NONE", id);
    int ok = wifi_command(cmd, reply, sizeof reply);
    explicit_bzero(cmd, sizeof cmd);
    if (ok)
        return id;
error:
    snprintf(cmd, sizeof cmd, "REMOVE_NETWORK %ld", id);
    wifi_command(cmd, reply, sizeof reply);
    return -1;
}
static void wifi_join_new(void) {
    if (!physical_key || !real)
        return;
    if (!wifi_open && (strlen(entry) < 8 || strlen(entry) > 63)) {
        info(tr("Пароль от 8 до 63 байт"));
        return;
    }
    int id = wifi_add(wifi_open ? NULL : entry);
    if (!wifi_open)
        explicit_bzero(entry, sizeof entry);
    if (id < 0) {
        info(tr("Ошибка сети Wi-Fi"));
        return;
    }
    wifi_run("new", id);
}
