#include <stdint.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
static int search_sensors(void) {
    // libcam.halsensor.so, ImgSensorDrv::impSearchSensor, CT07 stock.
    int sensor = open("/dev/kd_camera_hw", O_RDWR);
    if (sensor < 0)
        return 4;
    int detected = 0;
    for (unsigned socket = 1; socket <= 2; socket++) {
        for (unsigned index = 0; index < 2; index++) {
            uint32_t slots[2] = {(socket << 16) | index, 0};
            if (ioctl(sensor, _IOWR('i', 35, uint32_t[2]), slots) < 0) {
                perror("SET_DRIVER");
                continue;
            }
            int rc = ioctl(sensor, _IO('i', 30), 0);
            printf("socket=%u driver=%u result=%d errno=%d\n", socket, index, rc, rc < 0 ? errno : 0);
            if (rc == 0) {
                detected++;
                break;
            }
        }
    }
    close(sensor);
    return detected == 2 ? 0 : 1;
}
#include "dual.h"

int main(int argc, char **argv) {
    if (access("/etc/ct07-buildroot", F_OK))
        return 1;
    if (argc > 2 || (argc == 2 && strcmp(argv[1], "main") && strcmp(argv[1], "sub") &&
                     strcmp(argv[1], "search") && strcmp(argv[1], "dual")))
        return 1;
    if (argc == 2 && !strcmp(argv[1], "search")) {
        return search_sensors();
    }
    int isp = open("/dev/camera-isp", O_RDWR);
    if (isp < 0)
        return 2;
    volatile uint32_t *r = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, isp, 0x15008000);
    if (r == MAP_FAILED) {
        perror("seninf");
        return 3;
    }
    uint32_t control = r[0], clk = r[128], divider = r[129];
    printf("SENINF %08x CLK %08x DIV %08x\n", control, clk, divider);
    if (argc == 1)
        return 0;
    int fd = open("/dev/kd_camera_hw", O_RDWR);
    if (fd < 0)
        return 4;
    if (!strcmp(argv[1], "dual")) {
        int result = dual_search(fd, r);
        close(fd);
        munmap((void *)r, 4096);
        close(isp);
        return result;
    }
    uint32_t sub = !strcmp(argv[1], "sub"), socket = sub + 1;
    uint32_t slot[2] = {socket << 16 | sub, 0}, mclk[2] = {1, 1};
    if (ioctl(fd, _IOWR('i', 35, uint32_t[2]), slot) ||
        ioctl(fd, _IOWR('i', 70, uint32_t), &socket) ||
        ioctl(fd, _IOWR('i', 60, uint32_t[2]), mclk)) {
        perror("init");
        return 5;
    }
    // SeninfDrvImp::setMclk1 for 48 MHz parent and divide by two.
    r[128] = clk | 0x80000000u;
    r[0] = control | 0xc00;
    r[129] = (divider & ~0x3f3f3fu) | 0x10001u;
    r[128] = (r[128] & ~0x10000047u) | 1;
    usleep(1000);
    printf("active %08x %08x %08x\n", r[0], r[128], r[129]);
#ifdef CT07_TEST_DELAY
    int rc = system(sub ? "/sbin/insmod /run/ct07id.ko slot=2" : "/sbin/insmod /run/ct07id.ko slot=1");
    if (!rc) rc = system("/sbin/rmmod ct07id");
#else
    int rc = ioctl(fd, _IO('i', 30), 0);
    if (rc)
        perror("sensor");
    else
        puts("sensor ready");
#endif
    r[128] = clk;
    r[129] = divider;
    r[0] = control;
    mclk[0] = 0;
    ioctl(fd, _IOWR('i', 60, uint32_t[2]), mclk);
    close(fd);
    munmap((void *)r, 4096);
    close(isp);
    return rc != 0;
}
