// Exercise the actual browser and launcher without touching the live display.
#define main ct07_entrypoint
#include "../src/phone.c"
#undef main
#include <assert.h>

static void frame(unsigned char *dst) {
    assert(recv(fd_app, dst, sizeof rgb, MSG_WAITALL) == sizeof rgb);
}

int main(void) {
    alarm(12);
    real = 1;
    go(APPS);
    browse(7);
    assert(page == FILES);
    for (sel = 0; sel < nf && strcmp(files[sel], "Pixel.vxp"); sel++) {}
    assert(sel < nf);
    openfile();
    assert(page == JAVA && mre_app && !android_app && jpid > 0);
    frame(rgb);
    java_key('R', 0);
    java_key('R', 1);
    frame(pending);
    assert(memcmp(rgb, pending, sizeof rgb));
    press('e');
    assert(page == FILES && !mre_app && fd_app == -1 && !jpid);
    puts("MRE-browser-OK");
    return 0;
}
