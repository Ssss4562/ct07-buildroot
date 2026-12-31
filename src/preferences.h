#pragma once
#include "ui-text.h"
static int input_language = -1, tap_speed = 1, manual_clock;
static const int tap_ms[] = {450, 700, 1000, 1300};
static const char *const language_names[] = {"Русский", "English", "Українська"};
static int keyboard_language(void) { return input_language < 0 ? ui_language : input_language; }
static int default_mode(int upper) {
    const int first[] = {0, 2, 5};
    return first[keyboard_language()] + upper;
}
static void load_preferences(const char *s) {
    int ui, kb, speed, manual;
    if (sscanf(s, "%d%d%d%d", &ui, &kb, &speed, &manual) != 4 || (unsigned)ui >= LANG_COUNT ||
        kb < -1 || kb >= LANG_COUNT || (unsigned)speed >= 4 || (unsigned)manual > 1)
        return;
    ui_language = ui;
    input_language = kb;
    tap_speed = speed;
    manual_clock = manual;
}
static const int lock_intervals[] = {0, 30, 60, 120};
