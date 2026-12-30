#include <dirent.h>
#include "../modem/ussd.h"
#include "inbox.h"
static int reader_sms, ussd_read;
static int64_t ussd_limit;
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
