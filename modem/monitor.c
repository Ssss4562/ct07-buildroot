#include <ccci_abi.h>
#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <string.h>
int main(void) {
    int m = open("/dev/ccci_monitor", O_RDWR | O_CLOEXEC);
    if (m < 0) {
        perror("monitor");
        return 1;
    }
    unsigned int imgs[CCCI_MAX_IMG_NUM] = {CCCI_MD_IMG_LWG}, cfg[4] = {0, 0, 0, 0}, kind = 0,
                 zero = 0;
    if (ioctl(m, CCCI_IOC_SET_MD_IMG_EXIST, imgs) < 0) {
        perror("img");
        return 2;
    }
    if (ioctl(m, CCCI_IOC_GET_MD_TYPE, &kind) < 0 || kind != CCCI_MD_IMG_LWG) {
        fprintf(stderr, "unexpected type %u\n", kind);
        return 3;
    }
    if (ioctl(m, CCCI_IOC_UPDATE_SIM_SLOT_CFG, cfg) < 0) {
        perror("slot");
        return 4;
    }
    int boot = open("/sys/kernel/ccci/boot", O_WRONLY);
    if (boot < 0 || write(boot, "0", 1) != 1) {
        perror("boot");
        return 5;
    }
    close(boot);
    for (;;) {
        struct ccci_header h;
        int n = read(m, &h, sizeof h);
        if (n < 0 && errno == EINTR)
            continue;
        if (n != sizeof h) {
            perror("read");
            return 6;
        }
        if (h.data[0] != CCCI_MAGIC_NUM || h.chan_seq != CCCI_MONITOR_CH_ID)
            continue;
        fprintf(stderr, "MD1 event %08x\n", h.data[1]);
        switch (h.data[1]) {
        case CCCI_MD_MSG_BOOT_UP:
            if (ioctl(m, CCCI_IOC_SEND_RUN_TIME_DATA, &zero) < 0)
                perror("runtime");
            break;
        case CCCI_MD_MSG_BOOT_READY:
            close(open("/run/baseband/ready", O_CREAT | O_WRONLY, 0600));
            break;
        case CCCI_MD_MSG_SEND_BATTERY_INFO:
            ioctl(m, CCCI_IOC_SEND_BATTERY_INFO, &zero);
            break;
        case CCCI_MD_MSG_EXCEPTION:
        case CCCI_MD_MSG_BOOT_TIMEOUT:
            unlink("/run/baseband/ready");
            fprintf(stderr, "MD1 failed\n");
            break;
        }
    }
}
