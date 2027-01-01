// SPDX-License-Identifier: GPL-2.0-or-later
// DoomGeneric backend. No framebuffer, device nodes or user paths in the game.
#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <grp.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include "doomgeneric.h"
#include "doomkeys.h"

extern int menuactive, messageToPrint;
static unsigned char held[128];
static uint16_t pixels[320 * 200];
static const char *wad;
FILE *__real_fopen(const char *, const char *);
FILE *__wrap_fopen(const char *path, const char *mode) {
    if (wad && !strcmp(path, wad) && *mode == 'r') {
        int fd = dup(3);
        if (fd < 0) return NULL;
        lseek(fd, 0, SEEK_SET);
        FILE *f = fdopen(fd, mode);
        if (!f) close(fd);
        return f;
    }
    return __real_fopen(path, mode);
}
void DG_Init(void) {}
void DG_SetWindowTitle(const char *title) { (void)title; }
uint32_t DG_GetTicksMs(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)t.tv_sec * 1000u + t.tv_nsec / 1000000;
}
void DG_SleepMs(uint32_t ms) { usleep(ms * 1000); }
void DG_DrawFrame(void) {
    for (int i = 0; i < 320 * 200; i++) {
        uint32_t c = DG_ScreenBuffer[i];
        pixels[i] = ((c >> 8) & 0xf800) | ((c >> 5) & 0x7e0) | ((c >> 3) & 31);
    }
    // Backpressure keeps old frames from accumulating behind the display.
    if (send(0, pixels, sizeof pixels, MSG_NOSIGNAL) != sizeof pixels) _exit(0);
}
static unsigned char translate(int k) {
    switch (k) {
    case 'U': return KEY_UPARROW;
    case 'D': return KEY_DOWNARROW;
    case 'L': return KEY_LEFTARROW;
    case 'R': return KEY_RIGHTARROW;
    case 'o': return messageToPrint ? 'y' : menuactive ? KEY_ENTER : KEY_FIRE;
    case 'l': return KEY_ESCAPE;
    case 'g': return KEY_USE;
    case '*': return KEY_STRAFE_L;
    case '#': return KEY_STRAFE_R;
    case '9': return KEY_TAB;
    default: return k >= '1' && k <= '8' ? k : 0;
    }
}
int DG_GetKey(int *down, unsigned char *key) {
    unsigned char b;
    while (recv(0, &b, 1, MSG_DONTWAIT) == 1) {
        *down = !(b & 128);
        b &= 127;
        if (*down) held[b] = translate(b);
        *key = held[b];
        if (!*down) held[b] = 0;
        if (*key) return 1;
    }
    return 0;
}
int main(int argc, char **argv) {
    struct rlimit mem = {96<<20,96<<20}, size = {4<<20,4<<20};
    if ((argc != 2 && argc != 3) || (strcmp(argv[1],"doom.wad") && strcmp(argv[1],"doom2.wad"))) return 1;
    wad = argv[1];
    if (prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0) || setrlimit(RLIMIT_AS,&mem) ||
        setrlimit(RLIMIT_FSIZE,&size)) return 1;
    // The parent has selected a private save directory and opened the IWAD.
    if (!geteuid() && (chroot(".") || chdir("/") || setgroups(0,NULL) ||
                       setgid(11016) || setuid(11016))) return 1;
    clearenv();
    setenv("HOME","/",1);
    char *args[] = {"ct07-doom", "-iwad", argv[1], argc==3 && !strcmp(argv[2],"sfx")?"-nomusic":"-nosound", "-nomouse",
                    "-nojoy", "-novert", "-nogui", NULL};
    doomgeneric_Create(8,args);
    for (;;) doomgeneric_Tick();
}
