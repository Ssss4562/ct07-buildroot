// CT07: run the bundled ARMv7 APK on the factory ART, outside the phone UI.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#define BASE "/ct07-system/ct07-art"
#define APP_UID 11002
static void fail(const char *op) {
    perror(op);
    exit(71);
}
static void dir(const char *path, int writable) {
    if (mkdir(path, 0755) || (writable && chown(path, APP_UID, APP_UID)))
        fail(path);
}
static void bind_ro(const char *src, const char *dest, int directory) {
    if (directory)
        dir(dest, 0);
    else {
        int fd = open(dest, O_CREAT | O_EXCL | O_WRONLY, 0644);
        if (fd < 0)
            fail(dest);
        close(fd);
    }
    if (mount(src, dest, NULL, MS_BIND, NULL) ||
        mount(NULL, dest, NULL, MS_REMOUNT | MS_BIND | MS_RDONLY | MS_NOSUID | MS_NODEV, NULL))
        fail(src);
}
#ifdef CT07_NOTPIPE
#include "../notpipe/launch.h"
int main(int argc, char **argv) {
    (void)argv;
#else
int main(void) {
#endif
    pid_t parent = getppid();
    if (access("/etc/ct07-buildroot", F_OK) || chdir(BASE))
        return 70;
#ifdef CT07_NOTPIPE
    pipe_service(argc > 1);
#endif
    struct rlimit core = {0, 0};
    if (setrlimit(RLIMIT_CORE, &core) || unshare(CLONE_NEWNS) ||
        mount(NULL, "/", NULL, MS_PRIVATE | MS_REC, NULL))
        fail("namespace");
    umask(022);
    if (mkdir("root", 0700) && errno != EEXIST)
        fail("root");
    if (mount("tmpfs", "root", "tmpfs", MS_NOSUID, "mode=755,size=16m") || chdir("root"))
        fail("tmpfs");
    bind_ro(BASE "/system", "system", 1);
#ifdef CT07_NOTPIPE
    bind_ro(BASE "/notpipe/notpipe.apk", "demo.apk", 0);
    bind_ro(BASE "/notpipe/bridge.jar", "bridge.jar", 0);
#else
    bind_ro(BASE "/demo.apk", "demo.apk", 0);
#endif
    dir("dev", 0);
    const char *nodes[] = {"/dev/null",   "/dev/zero",    "/dev/ashmem",
                           "/dev/random", "/dev/urandom", NULL};
    for (int i = 0; nodes[i]; ++i) {
        struct stat st;
        const char *p = nodes[i];
        if (stat(p, &st) || !S_ISCHR(st.st_mode) || mknod(p + 1, S_IFCHR | 0600, st.st_rdev) ||
            chown(p + 1, APP_UID, APP_UID))
            fail(p);
    }
    dir("proc", 0);
    bind_ro("/proc/self", "proc/self", 1);
    bind_ro("/proc/cpuinfo", "proc/cpuinfo", 0);
    bind_ro("/proc/meminfo", "proc/meminfo", 0);
    dir("data", 1);
    dir("data/dalvik-cache", 1);
    dir("data/dalvik-cache/arm", 1);
    dir("data/tmp", 1);
    char boot[2048] = "BOOTCLASSPATH=";
    FILE *f = fopen("system/bootclasspath", "r");
    if (!f || !fgets(boot + 14, sizeof boot - 14, f))
        fail("bootclasspath");
    fclose(f);
    if (chroot(".") || chdir("/") || setgroups(0, NULL) || setgid(APP_UID) || setuid(APP_UID) ||
        prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) || prctl(PR_SET_PDEATHSIG, SIGKILL) ||
        getppid() != parent)
        fail("isolate");
    for (int i = 3; i < 4096; i++) {
#ifdef CT07_NOTPIPE
        if (i == 4) continue;
#endif
        close(i);
    }
    // Keep diagnostic output from bionic and the framework out of the RGB stream.
    if (dup2(1, 3) < 0 || dup2(2, 1) < 0)
        fail("frame fd");
    char *args[] = {"/system/bin/dalvikvm32",
                    "-Xms4m",
                    "-Xmx48m",
                    "-Xnorelocate",
                    "-Ximage:/system/framework/boot.art",
                    "-Xnodex2oat",
                    "-cp",
#ifdef CT07_NOTPIPE
                    "/bridge.jar:/demo.apk",
#else
                    "/system/bridge.jar:/demo.apk",
#endif
                    "ct07.Entry",
                    NULL};
    char *env[] = {"ANDROID_ROOT=/system",
                   "ANDROID_DATA=/data",
                   "TMPDIR=/data/tmp",
                   "PATH=/system/bin",
                   "LD_LIBRARY_PATH=/system/lib:/system/vendor/lib",
                   boot,
                   NULL};
    execve(args[0], args, env);
    fail("exec");
}
