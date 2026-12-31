// KPOC runs from the ramdisk without opening any storage or enabling USB data.
// The MediaTek PMIC owns charge control, unplug power-off and the long POWER press.
static void charge_round(int x, int y, int w, int h, int r, unsigned color) {
    for (int i = 0; i < h; i++) {
        int dy = i < r ? r - i : i >= h - r ? i + 1 - h + r : 0;
        int inset = 0;
        while ((r - inset) * (r - inset) + dy * dy > r * r)
            inset++;
        box(x + inset, y + i, w - 2 * inset, 1, color, 255);
    }
}
static void charge_draw(int percent, int active, int full, unsigned phase) {
    memset(fb, 0, sizeof fb);
    int known = percent >= 0 && percent <= 100;
    unsigned color = full                    ? 0x64ed99
                     : !active               ? 0x9caec2
                     : known && percent < 15 ? 0xff9752
                                             : 0x3cdeba;
    center(120, 54, 2, WHITE, full ? tr("Полный заряд") : active ? tr("Зарядка") : tr("Питание USB"));
    charge_round(103, 77, 34, 11, 4, 0xb8c9d4);
    charge_round(76, 85, 88, 133, 12, 0xd4e1eb);
    charge_round(80, 89, 80, 125, 9, 0x0b161f);
    int fill = full ? 115 : known ? (115 * percent + 50) / 100 : 0;
    for (int y = 0; y < 115; y++) {
        int n = 114 - y;
        unsigned c = n < fill ? mix(color, 0x001d29, 75 * n / 115) : 0x152634;
        int stripe = (int)(phase % 150) - 16 - n;
        if (active && !full && stripe >= 0 && stripe < 18)
            c = mix(c, n < fill ? WHITE : color, (18 - stripe) * 6);
        box(85, 94 + y, 70, 1, c, 255);
    }
    // A dark edge keeps the flash visible across the charge boundary.
    for (int k = 2; k >= 0; k -= 2)
        for (int i = 0; i < 56; i++) {
            int a = i < 30 ? 127 - i : 133 - (i - 30);
            int b = i < 26 ? 127 - i / 3 : 144 - (i - 26);
            if (i >= 30) {
                a = 122 - (i - 30) / 3;
                b = 141 - (i - 30);
            }
            if (a <= b)
                box(a - k, 123 + i - k, b - a + 1 + 2 * k, 1 + 2 * k, k ? 0x0b161f : WHITE, 255);
        }
    char value[24] = "—";
    if (known)
        snprintf(value, sizeof value, "%d%%", percent);
    center(120, 264, 4, color, value);
    center(120, 298, 0, 0x96a6b0, tr("Удерживайте отбой"));
}
static int charge_loop(unsigned char *mem, struct fb_fix_screeninfo *f, struct fb_var_screeninfo *v,
                       int keys) {
    int64_t start = now(), until = start + 12000, refresh = 0;
    int lit = -1, percent = -1, active = 0, full = 0;
    for (;;) {
        int64_t t = now();
        if (t >= refresh) {
            percent = readnum("/sys/class/power_supply/battery/capacity", -1);
            FILE *s = fopen("/sys/class/power_supply/battery/status", "r");
            char state[32] = "";
            if (s) {
                if (!fgets(state, sizeof state, s))
                    state[0] = 0;
                fclose(s);
            }
            full = !strncmp(state, "Full", 4);
            active = !strncmp(state, "Charging", 8);
            refresh = t + 1000;
            if (keys < 0)
                keys = keypad();
        }
        int awake = t < until;
        if (awake) {
            charge_draw(percent, active, full, (unsigned)((t - start) / 20));
            flush(mem, f, v);
        }
        if (lit != awake) {
            led(awake ? 35 : 0);
            lit = awake;
        }
        struct pollfd p = {.fd = keys, .events = POLLIN};
        int rc = poll(&p, 1, awake && active ? 80 : 1000);
        if (rc < 0 && errno != EINTR)
            return 1;
        if (rc > 0 && (p.revents & (POLLHUP | POLLERR | POLLNVAL))) {
            close(keys);
            keys = -1;
        }
        if (rc > 0 && (p.revents & POLLIN)) {
            struct input_event ev;
            while (read(keys, &ev, sizeof ev) == sizeof ev)
                if (ev.type == EV_KEY && ev.code == KEY_POWER && ev.value == 1)
                    until = now() + 12000;
        }
    }
}
