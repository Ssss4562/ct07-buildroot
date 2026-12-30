#pragma once
#include <dirent.h>
#define NTH_DIR "/run/internal/Themes"
static char nth_names[24][256], nth_labels[24][256];
static int nth_count;
static void nth_list(void) {
    nth_count = 0;
    if (!real || access("/run/internal-ready", F_OK))
        return;
    int fd = open(NTH_DIR, O_DIRECTORY | O_NOFOLLOW | O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return;
    DIR *dir = fdopendir(fd);
    if (!dir) {
        close(fd);
        return;
    }
    struct dirent *e;
    while (nth_count < 24 && (e = readdir(dir))) {
        const char *s = e->d_name;
        size_t n = strlen(s);
        if (n < 5 || n >= 256 || *s == '.' || strcasecmp(s + n - 4, ".nth"))
            continue;
        struct stat st;
        if (fstatat(fd, s, &st, AT_SYMLINK_NOFOLLOW) || !S_ISREG(st.st_mode) ||
            st.st_size > (16 << 20))
            continue;
        size_t start = strspn(s, "0123456789");
        if (start && start + 1 < n - 4 && s[start] == '_')
            start++;
        else
            start = 0;
        char label[256];
        memcpy(label, s + start, n - 4 - start);
        label[n - 4 - start] = 0;
        for (char *p = label; *p; p++)
            if (*p == '_' || (unsigned char)*p < 32)
                *p = ' ';
        int i = nth_count++;
        while (i > 0 && strcasecmp(label, nth_labels[i - 1]) < 0) {
            strcpy(nth_labels[i], nth_labels[i - 1]);
            strcpy(nth_names[i], nth_names[i - 1]);
            i--;
        }
        strcpy(nth_labels[i], label);
        strcpy(nth_names[i], s);
    }
    closedir(dir);
}
static int nth_open(int index) {
    int dir = open(NTH_DIR, O_DIRECTORY | O_NOFOLLOW | O_RDONLY | O_CLOEXEC);
    if (dir < 0)
        return -1;
    int fd = openat(dir, nth_names[index], O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    close(dir);
    struct stat st;
    if (fd >= 0 && (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size > (16 << 20))) {
        close(fd);
        return -1;
    }
    return fd;
}
