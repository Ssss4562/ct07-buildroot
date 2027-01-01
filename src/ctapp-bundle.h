#pragma once
#ifdef CTAPP_BUNDLE
#define CTA_RESOURCE(name) extern const unsigned char cta_##name[], cta_##name##_end[]
CTA_RESOURCE(lua);
CTA_RESOURCE(engine);
CTA_RESOURCE(launcher);
CTA_RESOURCE(diagnostic);
CTA_RESOURCE(monitor);
#undef CTA_RESOURCE

// Only fixed resources from this running version are staged. /run is tmpfs,
// outside both user storage and the persistent OTA transaction.
static char cta_worker[64];
static void cta_worker_clean(void) {
    if (*cta_worker) unlink(cta_worker);
    *cta_worker=0;
}
static int cta_resource(char path[static 64], const unsigned char *p, const unsigned char *end, mode_t mode) {
    snprintf(path,64,"/run/ct07-resource-XXXXXX");
    int fd=mkostemp(path,O_CLOEXEC);
    if (fd<0) { *path=0; return 0; }
    size_t left=(uintptr_t)end-(uintptr_t)p;
    while (left) {
        ssize_t n=write(fd,p,left);
        if (n<0 && errno==EINTR) continue;
        if (n<=0) break;
        p+=n;
        left-=n;
    }
    int ok=!left && !fchmod(fd,mode);
    if (close(fd) || !ok) { unlink(path); *path=0; return 0; }
    return 1;
}
static const char *cta_program(int game) {
    cta_worker_clean();
    if (!cta_resource(cta_worker,game?cta_engine:cta_lua,game?cta_engine_end:cta_lua_end,0700))
        return NULL;
    return cta_worker;
}
static int cta_sample_fd(int i) {
    static const unsigned char *const source[]={cta_launcher,cta_diagnostic,cta_monitor};
    static const unsigned char *const end[]={cta_launcher_end,cta_diagnostic_end,cta_monitor_end};
    char path[64];
    if ((unsigned)i>=3 || !cta_resource(path,source[i],end[i],0400)) return -1;
    int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    unlink(path);
    return fd;
}
#else
static void cta_worker_clean(void) {}
static const char *cta_program(int game) {
    return game?"/usr/bin/ct07-doom":"/usr/bin/ct07-app";
}
#endif
