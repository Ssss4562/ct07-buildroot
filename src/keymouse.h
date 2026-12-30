// Keypad to touch translation for the detached Android view. All timers use the UI clock.
enum ok_gesture { OK_FREE, OK_FIRST, OK_DELAY, OK_CONSUMED, OK_LONG };
struct keymouse {
    enum ok_gesture ok;
    int visible, x, y, directions, five;
    int64_t due, moving, next_step, last_motion, highlight;
};
static struct keymouse mouse;
static void mouse_reset(void) { mouse = (struct keymouse){.x = W / 2, .y = H / 2}; }
static void touch_at(int action, int x, int y) {
    unsigned char msg[] = {255, action, x, y >> 8, y};
    if (fd_app >= 0) {
        ssize_t n = send(fd_app, msg, sizeof msg, MSG_DONTWAIT | MSG_NOSIGNAL);
        // Keep the receiver from interpreting a truncated packet as another key.
        if (n != sizeof msg)
            shutdown(fd_app, SHUT_RDWR);
    }
}
static void mouse_button(int up) {
    if (mouse.visible) {
        touch_at(up, mouse.x, mouse.y);
        mouse.highlight = tick + 110;
    } else {
        java_key('o', up);
    }
}
static void mouse_single(void) {
    mouse_button(0);
    mouse_button(1);
    mouse.ok = OK_FREE;
}
static void mouse_scroll(int k) {
    // Swipe the content towards the opposite edge.
    int dx = (k == '4') - (k == '6'), dy = (k == '2') - (k == '8');
    int x = mouse.x, y = mouse.y;
    if (dx)
        x = x < 60 ? 60 : x > W - 61 ? W - 61 : x;
    if (dy)
        y = y < 70 ? 70 : y > H - 71 ? H - 71 : y;
    for (int i = -2; i <= 2; i++)
        touch_at(i == -2 ? 0 : i == 2 ? 1 : 2, x + dx * i * 30, y + dy * i * 35);
}
static void mouse_step(int distance) {
    int dx = !!(mouse.directions & 8) - !!(mouse.directions & 4);
    int dy = !!(mouse.directions & 2) - !!(mouse.directions & 1);
    int x = mouse.x + dx * distance, y = mouse.y + dy * distance;
    mouse.x = x < 0 ? 0 : x >= W ? W - 1 : x;
    mouse.y = y < 0 ? 0 : y >= H ? H - 1 : y;
    if ((mouse.ok == OK_LONG || mouse.five) && tick - mouse.last_motion >= 65) {
        touch_at(2, mouse.x, mouse.y);
        mouse.last_motion = tick;
    }
}
static int mouse_update(void) {
    int dirty = 0;
    if (mouse.ok == OK_DELAY && tick >= mouse.due) {
        mouse_single();
        dirty = 1;
    } else if (mouse.ok == OK_FIRST && tick >= mouse.due) {
        mouse_button(0);
        mouse.ok = OK_LONG;
        dirty = 1;
    }
    if (mouse.directions && tick >= mouse.next_step) {
        int64_t age = tick - mouse.moving;
        mouse_step(age >= 1000 ? 8 : 1 + (int)(age / 140));
        mouse.next_step = tick + 20;
        dirty = 1;
    }
    if (mouse.highlight && tick >= mouse.highlight) {
        mouse.highlight = 0;
        dirty = 1;
    }
    return dirty;
}
static int mouse_timed(void) {
    return mouse.directions || mouse.highlight || mouse.ok == OK_DELAY || mouse.ok == OK_FIRST;
}
static void android_key(int k, int up) {
    mouse_update();
    if (k == 'o') {
        if (mouse.five)
            return;
        if (!up) {
            if (mouse.ok == OK_DELAY) {
                mouse.visible = !mouse.visible;
                mouse.directions = 0;
                mouse.highlight = 0;
                mouse.ok = OK_CONSUMED;
            } else if (mouse.ok == OK_FREE) {
                mouse.ok = OK_FIRST;
                mouse.due = tick + (mouse.visible ? 500 : 300);
            }
        } else if (mouse.ok == OK_FIRST) {
            mouse.ok = OK_DELAY;
            mouse.due = tick + 250;
        } else if (mouse.ok == OK_LONG || mouse.ok == OK_CONSUMED) {
            if (mouse.ok == OK_LONG)
                mouse_button(1);
            mouse.ok = OK_FREE;
        }
        return;
    }
    if (!up && mouse.ok == OK_DELAY)
        mouse_single();
    int bit = k == 'U' ? 1 : k == 'D' ? 2 : k == 'L' ? 4 : k == 'R' ? 8 : 0;
    if (mouse.visible && bit) {
        if (up) {
            mouse.directions &= ~bit;
        } else if (!(mouse.directions & bit)) {
            if (mouse.ok == OK_FIRST) {
                mouse_button(0);
                mouse.ok = OK_LONG;
            }
            if (!mouse.directions) {
                mouse.moving = tick;
                mouse.next_step = tick + 170;
            }
            mouse.directions |= bit;
            mouse_step(3);
        }
    } else if (mouse.visible && k == '5') {
        if (mouse.ok == OK_FREE && mouse.five != !up) {
            mouse.five = !up;
            mouse_button(up);
        }
    } else if (mouse.visible && strchr("2468", k)) {
        if (!up && !mouse.five && mouse.ok == OK_FREE)
            mouse_scroll(k);
    } else {
        java_key(k, up);
    }
}
static void mouse_draw(void) {
    if (!mouse.visible)
        return;
    const char *shape[] = {"X",           "XX",       "X.X",      "X..X",      "X...X",
                           "X....X",      "X.....X",  "X......X", "X.......X", "X........X",
                           "X.....XXXXX", "X..X..X",  "X.X X..X", "XX  X..X",  "X    X..X",
                           "     X..X",   "      XX", NULL};
    unsigned fill = mouse.five || mouse.ok == OK_LONG ? 0x54dfff
                    : mouse.highlight                 ? 0xffc64a
                                                      : WHITE;
    for (int y = 0; shape[y]; y++) {
        for (int x = 0; shape[y][x]; x++) {
            char pixel = shape[y][x];
            if (pixel != ' ') {
                int px = mouse.x + (mouse.x > W - 12 ? -x : x);
                int py = mouse.y + (mouse.y > H - 18 ? -y : y);
                dot(px, py, pixel == 'X' ? 0x070c12 : fill, 255);
            }
        }
    }
}
