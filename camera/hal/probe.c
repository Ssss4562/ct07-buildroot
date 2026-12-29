// Minimal Bionic client of the Android camera sensor list on CT07.
extern void *sensor_list(void) __asm__("_ZN5NSCam11NSHalSensor13HalSensorList9singletonEv");
extern unsigned search(void *) __asm__("_ZN5NSCam11NSHalSensor13HalSensorList13searchSensorsEv");
extern unsigned count(void *) __asm__("_ZNK5NSCam11NSHalSensor13HalSensorList20queryNumberOfSensorsEv");
extern int dprintf(int, const char *, ...);
extern unsigned alarm(unsigned);
extern void _exit(int) __attribute__((noreturn));
extern int release_clocks(void);
void _start(void) {
    alarm(12);
    dprintf(1, "CT07: HAL loaded\n");
    void *list = sensor_list();
    if (!list) _exit(10);
    dprintf(1, "CT07: searching\n");
    unsigned n = search(list);
    unsigned found = count(list);
    if (release_clocks()) _exit(12);
    dprintf(1, "CT07: search=%u count=%u\n", n, found);
    _exit(found == 2 ? 0 : 11);
}

// No Android property service exists here. Suppress optional property writes
// (including libaed's early constructor) and forward sensor logs to stderr.
int property_set(const char *key, const char *value) { return -1; }
int __system_property_set(const char *key, const char *value) { return -1; }
int __android_log_write(int level, const char *tag, const char *msg) {
    return dprintf(2, "%s: %s\n", tag, msg);
}
extern int vsnprintf(char *, unsigned, const char *, __builtin_va_list);
int __android_log_print(int level, const char *tag, const char *fmt, ...) {
    __builtin_va_list ap;
    __builtin_va_start(ap,fmt);
    char line[512];
    int n = vsnprintf(line, sizeof line, fmt, ap);
    __builtin_va_end(ap);
    if (n > 0) __android_log_write(level,tag,line);
    return n;
}
