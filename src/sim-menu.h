#include <dirent.h>
#include "../modem/ussd.h"
static int mailcount, reader_sms, ussd_read;
static char mailname[60][40], mailtitle[60][116];
static int64_t ussd_limit;
static void mail_list(void) {
    mailcount = 0;
    DIR *dir = opendir("/run/phone/.sms");
    if (!dir)
        return;
    struct dirent *e;
    while ((e = readdir(dir))) {
        const char *s = e->d_name;
        if (strlen(s) != 26 || s[12] != '-' || strcmp(s + 22, ".txt") ||
            strspn(s, "0123456789-") != 22)
            continue;
        int i = 0;
        while (i < mailcount && strcmp(s, mailname[i]) < 0)
            i++;
        if (i >= 60)
            continue;
        if (mailcount < 60)
            mailcount++;
        for (int j = mailcount - 1; j > i; j--)
            strcpy(mailname[j], mailname[j - 1]);
        memcpy(mailname[i], s, 27);
    }
    closedir(dir);
    for (int i = 0; i < mailcount; i++) {
        char path[128], from[96] = "", stamp[48] = "";
        snprintf(path, sizeof path, "/run/phone/.sms/%.26s", mailname[i]);
        FILE *f = fopen(path, "r");
        if (f) {
            fgets(from, sizeof from, f);
            fgets(stamp, sizeof stamp, f);
            fclose(f);
        }
        from[strcspn(from, "\r\n")] = 0;
        snprintf(mailtitle[i], sizeof mailtitle[i], "%.5s  %s", stamp, *from ? from : "SMS");
    }
}
static char stk_items[32][160], stk_ids[32][5], stk_title[256];
static int stk_count, stk_kind;
static ino_t stk_inode;
static int load_stk(void) {
    FILE *f = fopen("/run/toolkit", "r");
    if (!f)
        return 0;
    struct stat st;
    if (fstat(fileno(f), &st)) {
        fclose(f);
        return 0;
    }
    stk_inode = st.st_ino;
    stk_count = stk_kind = 0;
    char line[256];
    if (fgets(line, sizeof line, f))
        stk_kind = atoi(line);
    if (!fgets(stk_title, sizeof stk_title, f))
        *stk_title = 0;
    stk_title[strcspn(stk_title, "\r\n")] = 0;
    while (stk_count < 32 && fgets(line, sizeof line, f)) {
        if (sscanf(line, "%3[0-9] %159[^\r\n]", stk_ids[stk_count], stk_items[stk_count]) == 2)
            stk_count++;
    }
    fclose(f);
    return stk_count || stk_kind == 33;
}
