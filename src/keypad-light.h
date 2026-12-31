#pragma once
// CT07 uses two binary PMIC outputs. Their brightness files accept 0..255,
// but each positive value selects the same current.
#ifndef KEYPAD_LED_DIR
#define KEYPAD_LED_DIR "/sys/class/leds"
#endif
static const int keypad_seconds[] = {0, 5, 10, 15, 30};
static const char *const keypad_labels[] = {"Выкл.", "5 секунд", "10 секунд", "15 секунд", "30 секунд"};
enum { KEYPAD_CHOICES = sizeof keypad_seconds / sizeof keypad_seconds[0] };
static int keypad_mode = 2;
static int64_t keypad_due;
static int keypad_state[2] = {-1, -1};

static void keypad_output(int on) {
    static const char *const paths[] = {KEYPAD_LED_DIR "/keyboard-backlight/brightness",
                                        KEYPAD_LED_DIR "/button-backlight/brightness"};
    if (!real) return;
    for (int i = 0; i < 2; i++) {
        if (keypad_state[i] == on) continue;
        int fd = open(paths[i], O_WRONLY | O_CLOEXEC | O_TRUNC);
        if (fd < 0) continue;
        const char *value = on ? "255\n" : "0\n";
        ssize_t size = on ? 4 : 2;
        if (write(fd, value, size) == size) keypad_state[i] = on;
        close(fd);
    }
}
static void keypad_dark(void) {
    keypad_due = 0;
    keypad_output(0);
}
static void keypad_touch(void) {
    if (!keypad_mode) {
        keypad_dark();
        return;
    }
    keypad_due = tick + keypad_seconds[keypad_mode] * 1000;
    keypad_output(1);
}
static void keypad_event(char key, int value, int asleep) {
    if (key && value == 1 && (!asleep || key == 'e')) keypad_touch();
}
static void keypad_timeout(int asleep) {
    if (keypad_due && (asleep || tick >= keypad_due)) keypad_dark();
}
static void keypad_load(const char *value) {
    for (int i = 0; i < KEYPAD_CHOICES; i++) {
        char buf[12];
        snprintf(buf, sizeof buf, "%d", keypad_seconds[i]);
        if (!strcmp(value, buf)) keypad_mode = i;
    }
}
