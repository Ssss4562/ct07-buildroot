#pragma once
// Java writes [token, volume, length (24-bit BE), audio bytes] to a private
// pipe. Zero length adjusts gain or stops. No path or command comes from the MIDlet.
// A single channel keeps the ALSA device exclusive. Return the token on EOF.
static int js_pipe = -1, js_file = -1, js_control = -1, js_token;
static pid_t js_pid;
static unsigned char js_header[5];
static int js_used, js_left;

static void js_ack(int token, int failed) {
    unsigned char result = token | (failed ? 128 : 0);
    if (fd_app >= 0 && token)
        send(fd_app, &result, 1, MSG_DONTWAIT | MSG_NOSIGNAL);
}
static void js_stop(void) {
    if (js_pid > 0) kill(js_pid, SIGTERM);
    if (js_control >= 0) close(js_control);
    js_control = -1;
    js_token = 0;
}
static void js_interrupt(void) {
    if (!js_token) return;
    js_ack(js_token, 1);
    js_stop();
}
static void js_status(void) {
    struct play_status progress;
    int n = recv(js_control, &progress, sizeof progress, MSG_DONTWAIT);
    if (n == sizeof progress && (progress.paused || progress.video)) js_interrupt();
    if (!n) {
        close(js_control);
        js_control = -1;
    }
}
static void js_close(void) {
    js_stop();
    if (js_pipe >= 0) close(js_pipe);
    if (js_file >= 0) close(js_file);
    js_pipe = js_file = -1;
    js_used = js_left = 0;
}
static int js_muted(void) {
    return profile_muted() || !level || phone_state || alerting || audio_pid || fm_pid || tone_pid;
}
static void js_play(void) {
    int token = js_header[0], gain = js_header[1];
    if (js_file >= 0 && gain && !js_muted() && lseek(js_file, 0, SEEK_SET) == 0) {
        int volume = (level * gain + 99) / 100;
        js_pid = spawn_player(js_file, volume, &js_control);
        if (js_pid > 0) js_token = token;
    }
    if (!js_token) js_ack(token, 1);
    if (js_file >= 0) close(js_file);
    js_file = -1;
    js_used = 0;
}
static void js_finished(int status) {
    js_pid = 0;
    js_ack(js_token, status != 0);
    js_stop();
    if (js_used == 5 && !js_left) js_play();
}
static void js_read(void) {
    if (js_used < 5) {
        int n = read(js_pipe, js_header + js_used, 5 - js_used);
        if (n <= 0) {
            if (!n || (errno != EAGAIN && errno != EINTR)) js_close();
            return;
        }
        js_used += n;
        if (js_used < 5) return;
        js_left = js_header[2] * 65536 + js_header[3] * 256 + js_header[4];
        if (!js_header[0] || js_header[0] > 31 || js_header[1] > 100 || js_left > (4 << 20)) {
            js_close();
            return;
        }
        if (!js_left) {
            if (js_token == js_header[0]) {
                if (js_header[1] && !js_muted()) {
                    char gain = '0' + (level * js_header[1] + 99) / 100;
                    send(js_control, &gain, 1, MSG_DONTWAIT | MSG_NOSIGNAL);
                } else js_stop();
            }
            js_used = 0;
            return;
        }
        js_stop();
        char path[] = "/run/ct07-sound-XXXXXX";
        js_file = mkostemp(path, O_CLOEXEC);
        if (js_file >= 0) unlink(path);
    }
    // Consume a bounded chunk each tick so large clips cannot starve the keypad.
    unsigned char data[16384];
    int n = read(js_pipe, data, js_left < (int)sizeof data ? js_left : (int)sizeof data);
    if (n <= 0) {
        if (!n || (errno != EAGAIN && errno != EINTR)) js_close();
        return;
    }
    if (js_file >= 0 && write(js_file, data, n) != n) {
        close(js_file);
        js_file = -1;
    }
    js_left -= n;
    if (!js_left && js_pid <= 0) js_play();
}
