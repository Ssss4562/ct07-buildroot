// CT07 entry point for uMTP-Responder 1.8.1. The kernel lacks POSIX mqueues.
// Omit the IPC server and start with only the exported folders and endpoints.
#define main umtprd_cli
#include "umtprd.c"
#undef main
#include <linux/capability.h>
#include <sys/syscall.h>
#include <sys/stat.h>
#include <sys/prctl.h>
#include <unistd.h>
int main(void) {
    if (chdir("/run/mtp-root") || chroot(".") || chdir("/"))
        return 2;
    struct __user_cap_header_struct h = { .version = _LINUX_CAPABILITY_VERSION_3 };
    struct __user_cap_data_struct caps[2] = {0};
    if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) || syscall(SYS_capset, &h, caps))
        return 3;
    umask(0077);
    return -main_thread("/mtp.conf");
}
