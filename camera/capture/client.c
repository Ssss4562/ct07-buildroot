extern int dprintf(int,const char*,...);
extern int access(const char*,int);
extern char *getenv(const char*);
extern void *dlopen(const char*,int);
extern void *dlsym(void*,const char*);
extern char *dlerror(void);
extern void _exit(int) __attribute__((noreturn));
extern int usleep(unsigned);
extern unsigned alarm(unsigned);
extern int strcmp(const char*,const char*);
extern char *strcpy(char*,const char*);
typedef struct module module;
typedef struct dev dev;
typedef struct {
    void *window, *callbacks, *enable, *disable, *enabled, *preview, *stop;
    void *other[20];
} camops;
struct dev {
    unsigned tag, version;
    module *mod;
    unsigned reserved[12];
    int (*close)(dev*);
    camops *ops;
    void *priv;
};
struct module {
    unsigned tag;
    unsigned short api,hal;
    const char *id,*name,*author;
    struct { int (*open)(module*,const char*,dev**); } *methods;
    void *dso;
    unsigned reserved[25];
    int (*count)(void);
    int (*info)(int,void*);
    void *cb, *vendor;
    int (*legacy)(module*,const char*,unsigned,dev**);
    void *torch;
    int (*init)(void);
};
#define log(...) dprintf(2,"CT07: " __VA_ARGS__)
void _Z15getMMSdkServicev(void **out) { *out=0; }
int property_get(const char *key,char *value,const char *def) {
    if (!strcmp(key,"ro.hardware") || !strcmp(key,"ro.board.platform")) def="mt6737t";
    if (!strcmp(key,"ro.build.version.sdk")) def="23";
    if (!strcmp(key,"service.nvram_init")) def="Ready";
    if (!def) def="";
    int i=0;
    while (i<91 && def[i]) {value[i]=def[i];i++;}
    value[i]=0; return i;
}
#include "preview.h"
static void *camera(void *arg) {
    alarm(16);
    streaming=access("/live",0)==0;
    int idx=access("/front",0)==0;
    log("module %d\n",idx);
    void *h=dlopen("/system/lib/hw/camera.mt6737t.so",2);
    if (!h) {log("dlopen %s\n",dlerror());_exit(1);}
    module *m=dlsym(h,"HMI");
    if (!m) _exit(2);
    log("api %x %s\n",m->api,m->name);
    if (m->api>=0x204 && m->init) log("init %d\n",m->init());
    int n=m->count();
    log("count %d\n",n);
    if (n<=idx) _exit(3);
    unsigned info[64]={0};
    int ret=m->info(idx,info);
    log("info %d facing %u rotation %u device %x\n",ret,info[0],info[1],info[2]);
    if (ret) _exit(4);
    dev *d=0;
    const char *id=idx?"1":"0";
    ret=m->legacy ? m->legacy(m,id,0x100,&d) : m->methods->open(m,id,&d);
    log("open %d %p\n",ret,d);
    if (ret || !d) _exit(5);
    log("device %x\n",d->version);
    int status=d->version==0x100?preview(d):7;
    log("close %d\n",d->close(d));
    _exit(status);
}
int property_set(const char *key, const char *value) { return -1; }
int __system_property_set(const char *key, const char *value) { return -1; }
int __android_log_write(int level, const char *tag, const char *msg) {
    return streaming ? 0 : dprintf(2, "%s: %s\n", tag, msg);
}
extern int vsnprintf(char *, unsigned, const char *, __builtin_va_list);
int __android_log_print(int level, const char *tag, const char *fmt, ...) {
    if (streaming) return 0;
    __builtin_va_list ap;
    __builtin_va_start(ap,fmt);
    char line[512];
    int n = vsnprintf(line, sizeof line, fmt, ap);
    __builtin_va_end(ap);
    if (n > 0) __android_log_write(level,tag,line);
    return n;
}
// Android's CPU boost service is absent. Leave the kernel governor in control.
int _ZN10CpuCtrlImp6enableERN7CpuCtrl13CPU_CTRL_INFOE(void *x,void *info) { return 0; }
int _ZN10CpuCtrlImp6enableERN7CpuCtrl19CPU_CTRL_RANGE_INFOE(void *x,void *info) { return 0; }
int _ZN10CpuCtrlImp7disableEv(void *x) { return 0; }
int _ZN17SensorListenerImp9isSupportEv(void *x) { return 0; }
int _ZN10CpuCtrlImp6uninitEv(void *x) { return 0; }
extern int pthread_create(unsigned*,void*,void*(*)(void*),void*);
extern int pthread_join(unsigned,void**);
void _start(void) {
    unsigned thread=0;
    if (pthread_create(&thread,0,camera,0)) _exit(15);
    pthread_join(thread,0);
    _exit(16);
}
