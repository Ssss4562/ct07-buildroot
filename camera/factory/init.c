// CT07 isolated, volatile sensor ID check for the original ARM32 or R8j ARM64 kernel.
// No block device nodes, network, shell, Android services or user data.
#define _GNU_SOURCE
#include <linux/reboot.h>
#include <sys/reboot.h>
#include <sys/mount.h>
#include <sys/syscall.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/utsname.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#define USB "/sys/class/android_usb/android0/"
static int put(const char *file, const char *s) {
    int f = open(file, O_WRONLY);
    if (f < 0)
        return -1;
    int rc = write(f, s, strlen(s)) == (ssize_t)strlen(s) ? 0 : -1;
    close(f);
    return rc;
}
static int camera_dev(const char *attr, const char *node) {
    unsigned major, minor;
    FILE *f = fopen(attr, "r");
    if (!f)
        return -1;
    int n = fscanf(f, "%u:%u", &major, &minor);
    fclose(f);
    if (n != 2 || !major || minor != 0)
        return -1;
    if (mknod(node, S_IFCHR | 0600, makedev(major, minor)) && errno != EEXIST)
        return -1;
    return open(node, O_RDWR);
}
static int identify(int fd, int slot) {
    int rc = -1;
    for (int i = 0; i < 2; i++) {
        uint32_t ids[2] = {(slot << 16) | i, 0};
        if (ioctl(fd, _IOWR('i', 35, uint32_t[2]), ids))
            continue;
        if (!ioctl(fd, _IO('i', 30), 0))
            return i + 1;
        rc = 0;
    }
    return rc;
}
#ifdef R8J
static int verify_version(void) {
    mkdir("/proc", 0555);
    if (mount("proc", "/proc", "proc", MS_RDONLY | MS_NODEV | MS_NOSUID | MS_NOEXEC, NULL))
        return 0;
    char line[512] = {0};
    FILE *f = fopen("/proc/version", "r");
    if (f) {
        fgets(line, sizeof line, f);
        fclose(f);
    }
    return strstr(line, "Linux version 3.18.140 (nomorecoolnicknames@ct07)") &&
           strstr(line, "#12 SMP PREEMPT");
}
static int clocked(int isp, int fd, uint32_t slot) {
    volatile uint32_t *r = mmap(NULL, 4096, PROT_READ|PROT_WRITE, MAP_SHARED, isp, 0x15008000);
    if (r == MAP_FAILED)
        return -2;
    uint32_t control = r[0], clk = r[128], divider = r[129];
    uint32_t ids[2] = {(slot << 16) | (slot - 1), 0}, mclk[2] = {1, 1};
    int result = -1;
    if (!ioctl(fd, _IOWR('i', 35, uint32_t[2]), ids) &&
        !ioctl(fd, _IOWR('i', 70, uint32_t), &slot) &&
        !ioctl(fd, _IOWR('i', 60, uint32_t[2]), mclk)) {
        r[128] = clk | 0x80000000u;
        r[0] = control | 0xc00;
        r[129] = (divider & ~0x3f3f3fu) | 0x10001u;
        r[128] = (r[128] & ~0x10000047u) | 1;
        usleep(10000);
        result = ioctl(fd, _IO('i', 30), 0) == 0;
        r[128] = clk;
        r[129] = divider;
        r[0] = control;
        mclk[0] = 0;
        ioctl(fd, _IOWR('i', 60, uint32_t[2]), mclk);
    }
    munmap((void *)r, 4096);
    return result;
}
#endif
static void report(const char *result) {
    put(USB "enable", "0");
    put(USB "iProduct", result);
    put(USB "idVendor", "18d1");
    put(USB "idProduct", "d001");
    put(USB "functions", "rndis");
    put(USB "enable", "1");
}
int main(void) {
    if (getpid() != 1)
        return 64;
    struct utsname u;
    mkdir("/sys", 0755);
    mkdir("/dev", 0755);
    int ok = !mount("sysfs", "/sys", "sysfs", MS_NOSUID | MS_NOEXEC | MS_NODEV, NULL) &&
             !mount("tmpfs", "/dev", "tmpfs", MS_NOSUID | MS_NOEXEC, "mode=0755") && !uname(&u) &&
#ifdef R8J
             !strncmp(u.release, "3.18.140", 8);
#else
             !strncmp(u.release, "3.18.19", 7);
#endif
    if (!fork()) {
        sleep(35);
        reboot(RB_AUTOBOOT);
        _exit(1);
    }
#ifdef R8J
    int version_ok = verify_version();
    ok = ok && version_ok;
#endif
    int cam = -1, isp = -1;
    for (int t = 0; ok && t < 50; t++) {
        if (isp < 0)
            isp = camera_dev("/sys/class/ispdrv/camera-isp/dev", "/dev/camera-isp");
        if (cam < 0)
            cam = camera_dev("/sys/class/sensordrv/kd_camera_hw/dev", "/dev/kd_camera_hw");
        if (cam >= 0 && isp >= 0)
            break;
        usleep(100000);
    }
    char result[64] = "CT07-NO-DEV";
#ifdef R8J
    strcpy(result, version_ok ? "CT07-R8J12-NODEV" : "CT07-VERSION-MISMATCH");
#endif
    if (ok && isp >= 0 && cam >= 0) {
        int main_id = identify(cam, 1);
        int sub_id = identify(cam, 2);
#ifdef R8J
        int main_clk = clocked(isp, cam, 1);
        int sub_clk = clocked(isp, cam, 2);
        snprintf(result, sizeof result, "CT07-R8J12-M%d-S%d-CLK%d-%d", main_id, sub_id,
                 main_clk, sub_clk);
#else
        snprintf(result, sizeof result, "CT07-ID-M%d-S%d", main_id, sub_id);
#endif
    }
    if (cam >= 0)
        close(cam);
    if (isp >= 0)
        close(isp);
    for (int i = 0; i < 30 && access(USB "enable", F_OK); i++)
        usleep(100000);
    report(result);
    sleep(10);
#ifdef R8J
    reboot(RB_AUTOBOOT);
#endif
    syscall(SYS_reboot, LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2, LINUX_REBOOT_CMD_RESTART2,
            "bootloader");
    reboot(RB_AUTOBOOT);
    for (;;)
        pause();
}
