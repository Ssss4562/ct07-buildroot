#pragma once
static const char *torch_device = "/sys/class/flash_led/flash_led_class/device";
static int torch_on;
static int64_t zero_due;

static int torch_write(int on) {
    int fd = open(torch_device, O_WRONLY | O_CLOEXEC);
    if (fd < 0)
        return 0;
    int ok = write(fd, on ? "1\n" : "0\n", 2) == 2;
    close(fd);
    return ok && readnum(torch_device, -1) == on;
}
static void torch_toggle(void) {
    if (!real) {
        torch_on = !torch_on;
        return;
    }
    if (!physical_key)
        return;
    int state = readnum(torch_device, -1);
    if (state < 0 || !torch_write(!state)) {
        info("Фонарик недоступен");
        return;
    }
    torch_on = !state;
}
static const char *torch_label(void) {
    return torch_on ? "Фонарик вкл." : "Фонарик выкл.";
}
static void torch_indicator(void) {
    if (!torch_on)
        return;
    int x = SE && page == HOME ? 47 : 4;
    int y = SE && page == HOME ? 79 : 99;
    box(x, y, 111, 23, 0x071626, 205);
    box(x + 6, y + 10, 9, 5, WHITE, 255);
    box(x + 15, y + 8, 3, 9, WHITE, 255);
    for (int i = 0; i < 8; i++)
        box(x + 20 + i, y + 10 - i / 2, 1, 5 + 2 * (i / 2), 0xffe069, 255 - 18 * i);
    text(x + 33, y + 17, 1, 0xffea8c, "Фонарик");
}
