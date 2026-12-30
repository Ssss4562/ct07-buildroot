// Exercise the actual framebuffer renderer, without device data or input.
#define main ct07_entrypoint
#include "../src/phone.c"
#undef main
static void screen(const char *name, int skin, int target, int cursor) {
    char path[128];
    snprintf(path, sizeof path, "work/public/%s.ppm", name);
    FILE *f = fopen(path, "wb");
    if (!f) exit(1);
    theme = skin;
    page = target;
    sel = cursor;
    wallpaper();
    render();
    ppm(f);
    fclose(f);
}
int main(void) {
    char data[] = "1 1 31\n25020\n1 1 24\n25099\n";
    FILE *f = fmemopen(data, strlen(data), "r");
    slot_read(0, f);
    slot_read(1, f);
    fclose(f);
    tick = 4000;
    charge = 88;
    wifi = 1;
    strcpy(clocktext, "12:45");
    strcpy(datetext, "Ср 30.12.2026");
    charging = alarm_enabled = 1;
    screen("home", 0, HOME, 0);
    charging = alarm_enabled = 0;
    screen("nokia", 0, MENU, 0);
    screen("sony", 3, MENU, 3);
    charging = alarm_enabled = 1;
    screen("standby", 3, HOME, 0);
    charging = alarm_enabled = 0;
    screen("dual-sim", 0, SIM_MENU, 1);
    screen("sounds", 3, SOUNDS, 0);
    screen("camera", 3, CAMERA, 0);
    screen("media", 0, MEDIA, 0);
    screen("settings", 0, SETTINGS, 4);
    screen("power", 3, POWER_MENU, 0);
    usb_popup = 1;
    screen("usb", 3, USB_PANEL, 2);
    strcpy(adb_hash, "0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF");
    screen("trust", 0, ADB_TRUST, 1);
    screen("trust-se", 3, ADB_TRUST, 1);
    return 0;
}
