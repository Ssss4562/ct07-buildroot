// Included in mnld_main.c by gps/build. Only the local UI socket receives positions.
#include <sys/socket.h>
#include "sample.h"
static void ct07_report(mnld_state_t *st) {
    struct gps_sample s = {0};
    pthread_mutex_lock(&st->lock);
    s.epochs = st->epochs_closed;
    s.channels = st->last.n;
    s.usable = st->fix.nsv;
    for (int i = 1; i <= 32; i++)
        s.eph += !!st->eph_valid[i];
    for (int i = 0; i < st->last.n; i++) {
        unsigned char strength = st->last.ch[i].cn0;
        for (int j = 0; j < 12; j++) {
            if (strength > s.strength[j]) {
                unsigned char lower = s.strength[j];
                s.strength[j] = strength;
                strength = lower;
            }
        }
    }
    if (st->fix_valid && st->fix.valid && st->fix.used >= 4 && st->nmea_idle == 0) {
        s.valid = 1;
        s.used = st->fix.used;
        s.lat = st->fix.lat * 180 / M_PI;
        s.lon = st->fix.lon * 180 / M_PI;
        s.alt = st->fix.alt;
        s.hdop = st->fix.hdop;
    }
    pthread_mutex_unlock(&st->lock);
    if (getenv("CT07_GPS_CHECK")) {
        printf("epochs=%u channels=%d usable=%d eph=%d fix=%d\n", s.epochs, s.channels, s.usable,
               s.eph, s.valid);
        fflush(stdout);
    } else
        send(STDOUT_FILENO, &s, sizeof s, MSG_DONTWAIT | MSG_NOSIGNAL);
}
