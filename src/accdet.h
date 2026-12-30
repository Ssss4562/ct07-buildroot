#pragma once
#include "../audio/jack.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

// On this CT07 kernel HOOK_SWITCH -> PLUG_OUT leaves h2w at 2 when
// the separate PMIC EINT removal interrupt is lost. Only the UI probes
// ACCDET. PCM and call processes use the resulting transient marker.
struct jack_watch {
    int raw, samples, released;
    int64_t next;
    long long interrupts;
};
static struct jack_watch jack_watch;

// MT6328 pmic_access uses a short hex address alone to select a read.
// Only these two constant three-byte selectors are used, with no data.
static int accdet_read(int control) {
    const char *node = "/sys/devices/platform/mt-pmic/pmic_access";
    int fd = open(node, O_WRONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) return -1;
    ssize_t n = write(fd, control ? "F16" : "F30", 3);
    close(fd);
    if (n != 3) return -1;
    FILE *f = fopen(node, "r");
    if (!f) return -1;
    unsigned value;
    int ok = fscanf(f, "%u", &value) == 1 && value <= 65535;
    fclose(f);
    return ok ? (int)value : -1;
}
// IRQ number and number of online CPUs can both change.
static long long pmic_interrupts(void) {
    FILE *f = fopen("/proc/interrupts", "r");
    if (!f) return -1;
    char line[256];
    long long count = -1;
    while (fgets(line, sizeof line, f)) {
        char *p = strchr(line, ':');
        if (!p || !strstr(p, "pmic-eint")) continue;
        p++;
        for (;;) {
            char *next;
            long long v = strtoll(p, &next, 10);
            if (next == p) break;
            if (count < 0) count = 0;
            count += v;
            p = next;
        }
        break;
    }
    fclose(f);
    return count;
}
static int accdet_empty(int ctrl, int state) {
    // If the no-mic timer shut down the comparator, its last value is stale.
    // Require both the live AB bits (3:2) and the latched AB bits (7:6).
    return ctrl == 5 && state >= 0 && (state & 0xcc) == 0xcc;
}
static void jack_sample(struct jack_watch *w, int64_t now, int empty) {
    if (!empty) {
        w->samples = w->released = 0;
        w->next = now + 1000;
    } else if (++w->samples >= 3) {
        w->released = 1;
        w->samples = 3;
        w->next = now + 600;
    } else {
        w->next = now + 300;
    }
}
static int jack_refresh(int64_t now) {
    struct jack_watch *w = &jack_watch;
    int raw = jack_raw();
    if (raw < 0) return -1;
    if (raw != w->raw) {
        *w = (struct jack_watch){.raw = raw, .interrupts = -1};
        unlink(JACK_RELEASED);
    }
    if (raw != JACK_HEADPHONES || now < w->next)
        return w->released ? JACK_NONE : raw;
    long long irq = pmic_interrupts();
    // Avoid polling PMIC registers continuously while the cable is steady.
    if (irq >= 0 && irq == w->interrupts && (!w->samples || w->released)) {
        w->next = now + (w->released ? 600 : 1000);
        return w->released ? JACK_NONE : raw;
    }
    w->interrupts = irq;
    int ctrl = accdet_read(1);
    int state = ctrl == 5 ? accdet_read(0) : -1;
    int previous = w->released;
    jack_sample(w, now, accdet_empty(ctrl, state));
    if (w->released && !previous) {
        int fd = open(JACK_RELEASED, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600);
        if (fd >= 0) close(fd);
        else if (access(JACK_RELEASED, F_OK)) jack_sample(w, now, 0);
    } else if (!w->released && previous) {
        unlink(JACK_RELEASED);
    }
    return w->released ? JACK_NONE : raw;
}
