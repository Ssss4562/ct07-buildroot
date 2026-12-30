#include <assert.h>
#include <stdio.h>
#include "../audio/jack.h"
static int changed[64], ctl[64], mode, muted;
static int mix(int id, int value) {
    changed[id] = 1;
    ctl[id] = value;
    assert(!ctl[12] && !(ctl[3] && (ctl[1] || ctl[2])));
    return 0;
}
static int say(int msg, int value, int ack) {
    if (msg == 0x2f22) {
        assert(ack);
        mode = value;
    } else if (msg == 0x2f02)
        muted = value;
    else assert(msg == 0x2f00 && value <= 0);
    return 0;
}
#include "route.h"
int main(void) {
    assert(!mic_on(0) && !volume(0, 18) && !output_on(0));
    int old = 0;
    int types[] = {1, 2, 0, 2, 1, 0};
    for (int i = 0; i < 6; i++) {
        int jack = types[i], hs = jack == JACK_HEADSET;
        assert(!switch_route(old, jack, 18, i % 2));
        assert(muted == i % 2 && mode == !!jack);
        assert(ctl[15] && ctl[16] == hs && ctl[28] == hs);
        assert(ctl[19] == 1 + hs && ctl[38] == 1 + hs);
        assert(ctl[1] == !!jack && ctl[2] == !!jack && ctl[3] == !jack);
        old = jack;
    }
    puts("Call routes, hotplug and mute OK");
}
