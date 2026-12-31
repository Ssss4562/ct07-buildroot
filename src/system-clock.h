#pragma once
#include <linux/rtc.h>
#include <sys/file.h>

static int64_t sim_offset;
static time_t clock_now(void) { return time(NULL) + sim_offset; }
static void clock_labels_refresh(void) {
    time_t t = clock_now();
    localtime_r(&t, &today);
    strftime(clocktext, sizeof clocktext, "%H:%M", &today);
    snprintf(datetext, sizeof datetext, "%s %02d.%02d.%04d", tr(days[today.tm_wday]), today.tm_mday,
             today.tm_mon + 1, today.tm_year + 1900);
}

// A matching FD 8 identifies only the supervisor and children holding the
// ct07-time lock. Existing installations may have started it before an OTA.
static void stop_time_tasks(int lockfd, int supervisor) {
    struct stat lock;
    if (fstat(lockfd, &lock))
        return;
    DIR *dir = opendir("/proc");
    if (!dir)
        return;
    struct dirent *e;
    while ((e = readdir(dir))) {
        int pid = atoi(e->d_name);
        if (pid <= 1 || pid == getpid())
            continue;
        char path[64], name[32] = {0};
        struct stat st;
        snprintf(path, sizeof path, "/proc/%d/fd/8", pid);
        if (stat(path, &st) || st.st_ino != lock.st_ino || st.st_dev != lock.st_dev)
            continue;
        snprintf(path, sizeof path, "/proc/%d/comm", pid);
        FILE *f = fopen(path, "r");
        if (!f)
            continue;
        int ok = fscanf(f, "%31s", name) == 1;
        fclose(f);
        if (ok &&
            (supervisor ? !strcmp(name, "ct07-time") : !strcmp(name, "ntpd") || !strcmp(name, "sleep")))
            kill(pid, SIGTERM);
    }
    closedir(dir);
}
static int time_lock = -1;
static int pause_sync(void) {
    if (time_lock >= 0)
        return 1;
    int fd = open("/run/lock/ntp", O_CREAT | O_WRONLY | O_CLOEXEC, 0600);
    if (fd < 0)
        return 0;
    for (int i = 0; i < 30; i++) {
        if (!flock(fd, LOCK_EX | LOCK_NB)) {
            time_lock = fd;
            unlink("/run/ntp-synced");
            unlink("/run/rtc-saved");
            return 1;
        }
        if (i == 0)
            stop_time_tasks(fd, 1);
        if (i == 2 || i == 10)
            stop_time_tasks(fd, 0);
        usleep(10000);
    }
    close(fd);
    return 0;
}
static int start_sync(void) {
    if (time_lock >= 0) {
        close(time_lock);
        time_lock = -1;
    }
    pid_t pid = fork();
    if (!pid) {
        setsid();
        execl("/usr/bin/ct07-time", "ct07-time", (char *)0);
        _exit(127);
    }
    return pid > 0;
}
static void clock_init(void) {
    if (!manual_clock) {
        start_sync();
        return;
    }
    pause_sync();
    // Init clamps old time to the build epoch. Restore a deliberate earlier
    // calendar date from the UTC hardware clock on the first launch only.
    int flag = open("/run/manual-clock", O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, 0600);
    if (flag < 0)
        return;
    close(flag);
    int fd = open("/dev/rtc0", O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return;
    struct rtc_time hw;
    if (!ioctl(fd, RTC_RD_TIME, &hw) && hw.tm_year >= 70 && hw.tm_year <= 137) {
        struct tm tm = {.tm_year = hw.tm_year,
                        .tm_mon = hw.tm_mon,
                        .tm_mday = hw.tm_mday,
                        .tm_hour = hw.tm_hour,
                        .tm_min = hw.tm_min,
                        .tm_sec = hw.tm_sec};
        time_t t = timegm(&tm);
        if (t >= 0 && t < readnum("/etc/epoch", 0))
            clock_settime(CLOCK_REALTIME, &(struct timespec){.tv_sec = t});
    }
    close(fd);
}
static int write_rtc(time_t value) {
    struct tm tm;
    if (!gmtime_r(&value, &tm))
        return 0;
    struct rtc_time hw = {.tm_year = tm.tm_year,
                          .tm_mon = tm.tm_mon,
                          .tm_mday = tm.tm_mday,
                          .tm_hour = tm.tm_hour,
                          .tm_min = tm.tm_min,
                          .tm_sec = tm.tm_sec,
                          .tm_wday = tm.tm_wday,
                          .tm_yday = tm.tm_yday};
    int fd = open("/dev/rtc0", O_RDWR | O_CLOEXEC);
    if (fd < 0)
        return 0;
    int ok = !ioctl(fd, RTC_SET_TIME, &hw);
    close(fd);
    return ok;
}
