// Device integration check. Print counters only, never coordinates.
#define main ui_entry
#include "../src/phone.c"
#undef main
int main(void) {
    if (access("/etc/ct07-buildroot", F_OK) || access("/run/system-ready", F_OK))
        return 1;
    real = 1;
    tick = last_input = now();
    go(GPS_PANEL);
    physical_key = 1;
    press('o');
    physical_key = 0;
    int64_t until = tick + 30000;
    unsigned seen = 0;
    int valid = 0, channels = 0;
    while ((gps_pid || gps_retry_at) && tick < until) {
        usleep(100000);
        tick = now();
        gps_poll();
        int status;
        if (gps_pid && waitpid(gps_pid, &status, WNOHANG) == gps_pid)
            gps_done(status);
        if (!gps_last || position.epochs == seen)
            continue;
        seen = position.epochs;
        if (position.valid)
            valid++;
        if (position.channels > channels)
            channels = position.channels;
        render();
        if (seen >= 12)
            break;
    }
    press('r');
    int status = 0;
    for (int i = 0; i < 60 && gps_pid; i++) {
        usleep(100000);
        tick = now();
        gps_poll();
        if (waitpid(gps_pid, &status, WNOHANG) == gps_pid)
            gps_done(status);
    }
    printf("epochs=%u max_channels=%d fixes=%d stop_status=%d\n", seen, channels, valid, status);
    return seen < 12 || status || gps_pid || position.valid || gps_fd >= 0 || page == GPS_PANEL;
}
