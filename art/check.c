// Device integration check using the production socket and UI render path.
// No access to the physical keypad, display, contacts or modem.
#define main phone_entry
#include "../src/phone.c"
#undef main
#include <assert.h>

static void frame(void) {
    assert(recv(fd_app, rgb, sizeof rgb, MSG_WAITALL) == sizeof rgb);
    have_frame = 1;
}
static void tap_key(char k) {
    press(k);
    tick += 45;
    android_key(k, 1);
    tick += 55;
}
int main(void) {
    alarm(20);
    tick = 1000;
    launch_vm(1);
    assert(page == JAVA && android_app && jpid > 0);
    frame();
    tap_key('1');
    frame();
    tap_key('2');
    frame();
    tap_key('3');
    frame();
    tap_key('R');
    frame();
    tap_key('U');
    frame();
    tap_key('R');
    frame();
    memcpy(pending, rgb, sizeof rgb);
    tap_key('*');
    frame();
    tap_key('1');
    frame();
    tap_key('2');
    frame();
    tap_key('3');
    frame();
    tap_key('o');
    tap_key('o');
    assert(mouse.visible);
    for (int i = 0; i < 33; i++)
        tap_key('R');
    for (int i = 0; i < 5; i++)
        tap_key('U');
    tap_key('5');
    frame();
    frame();
    tap_key('o');
    tick += 260;
    assert(mouse_update());
    frame();
    frame();
    for (int i = 0; i < 18; i++)
        tap_key('L');
    for (int i = 0; i < 10; i++)
        tap_key('D');
    tap_key('5');
    frame();
    frame();
    assert(memcmp(pending, rgb, sizeof rgb) == 0);
    tick += 500;
    mouse_update();
    render();
    FILE *f = fopen("/run/art-check.ppm", "wb");
    assert(f);
    ppm(f);
    assert(!fclose(f));
    tap_key('o');
    tap_key('o');
    assert(!mouse.visible);
    press('e');
    assert(!jpid && fd_app < 0 && !android_app && page == HOME);
    puts("ART keyboard, pointer, touch, matching results and exit OK");
}
