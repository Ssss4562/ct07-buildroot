// CT07 mixer IDs from card 0. Match the vendor audio_device.xml input paths.
static int mic_on(int jack) {
    int hs = jack == JACK_HEADSET;
    return mix(28, hs) || mix(15, 1) || (hs && mix(16, 1)) ||
           mix(19, 1 + hs) || mix(38, 1 + hs);
}
static int mic_off(void) {
    return mix(19, 0) || mix(38, 0) || (changed[16] && mix(16, 0)) || mix(15, 0);
}
static int output_off(void) {
    int failed = 0;
    for (int id = 1; id <= 3; id++)
        if (changed[id] && mix(id, 0)) failed = 1;
    return failed;
}
static int output_on(int jack) {
    if (!jack) return mix(3, 1);
    return mix(12, 0) || mix(1, 1) || mix(2, 1);
}
static int volume(int jack, int db) {
    // Limit the jack to -10 dB analog, then attenuate through the modem.
    if (jack) return mix(6, 18) || mix(7, 18) || say(0x2f00, -4 * (db - 8), 0);
    return mix(8, db > 18 ? 18 : db) || say(0x2f00, db > 18 ? -4 * (db - 18) : 0, 0);
}
static int switch_route(int old, int next, int db, int muted) {
    int change_input = (old == JACK_HEADSET) != (next == JACK_HEADSET);
    return say(0x2f02, 1, 0) || output_off() ||
           (change_input && (mic_off() || mic_on(next))) ||
           (!!old != !!next && say(0x2f22, !!next, 1)) ||
           volume(next, db) || output_on(next) || say(0x2f02, muted, 0);
}
