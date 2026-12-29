extern int dup(int);
extern int openat(int,const char*,int,...);
extern int strncmp(const char*,const char*,unsigned);
extern void *calloc(unsigned,unsigned);
extern void free(void*);
extern void *mmap(void*,unsigned,int,int,int,unsigned);
extern int munmap(void*,unsigned);
extern char *strstr(const char*,const char*);
int open(const char *p,int flags,unsigned mode) {
    if (!strcmp(p,"/proc/m4u")) return dup(90);
    if (!strcmp(p,"/proc/mtk_cmdq")) return dup(91);
    return openat(-100,p,flags,mode);
}
typedef struct mem {
    unsigned char *data;
    unsigned size;
    void *handle;
    void (*release)(struct mem*);

} mem;
static void release(mem *m) {
    // HAL passes a copy of camera_memory_t. The client owns these three
    // buffers until process exit, after the last callback has finished.
    (void)m;
}
static mem *alloc(int fd,unsigned size,unsigned n,void *user) {
    if (!n || !size || n>64 || size>0x2000000/n) return 0;
    mem *m=calloc(1,sizeof *m);
    if (!m) return 0;
     m->size=size*n; m->handle=m; m->release=release;
    m->data=mmap(0,m->size,3,fd<0?0x22:1,fd,0);
    if (m->data==(void*)-1) {free(m);return 0;}
    log("memory fd=%d size=%u n=%u\n",fd,size,n);
    return m;
}
#include "frame.h"
extern void *memcpy(void*,const void*,unsigned);
static struct camera_frame *shared;
static unsigned frames;
static int streaming;
static void notify(int kind,int a,int b,void *u) {
    if (kind==1) log("camera error %d %d\n",a,b);
}
static void data(int kind,const mem *m,unsigned i,void *meta,void *u) {
    if (!(kind&16) || !m || !m->data || m->size!=FRAME_BYTES || i) return;
    if (shared && !load_counter(&shared->stop)) {
        // Odd sequence while copying. Only publish complete NV21 frames.
        __atomic_add_fetch(&shared->sequence,1,__ATOMIC_ACQ_REL);
        memcpy(shared->nv21,m->data,FRAME_BYTES);
        __atomic_add_fetch(&shared->sequence,1,__ATOMIC_RELEASE);
    }
    unsigned n=__atomic_add_fetch(&frames,1,__ATOMIC_RELEASE);
    if (!shared && (n==1 || n==12)) {
        unsigned low=255,high=0;
        for (unsigned j=0;j<640*480;j+=101) {
            unsigned y=m->data[j];
            if (y>high) high=y;
            if (y<low) low=y;
        }
        log("FRAME %u size=%u min=%u max=%u\n",n,m->size,low,high);
    }
}
static void timestamp(long long t,int k,const mem *m,unsigned i,void *u) {}
static int preview(dev *d) {
    void **ops=(void**)d->ops;
    char *(*get)(dev*)=ops[18];
    void (*put)(dev*,char*)=ops[19];
    void (*callbacks)(dev*,void*,void*,void*,void*,void*)=ops[1];
    void (*enable)(dev*,int)=ops[2];
    int (*start)(dev*)=ops[5];
    void (*stop)(dev*)=ops[6];
    if (streaming) {
        shared=mmap(0,sizeof *shared,3,1,0,0);
        if (shared==(void*)-1) return 8;
    }
    callbacks(d,notify,data,timestamp,alloc,0);
    enable(d,17);
    char *parameters=get(d);
    if (parameters) {
        int (*set)(dev*,const char*)=ops[17];
        log("set %d\n",set(d,parameters));
        log("params %.40s %.38s\n",strstr(parameters,"preview-size="),strstr(parameters,"preview-format="));
        put(d,parameters);
    }
    log("starting\n");
    int ret=start(d);
    log("start %d\n",ret);
    if(!ret) {
        unsigned prev=0,stale=0;
        while (shared ? !load_counter(&shared->stop) : load_counter(&frames)<14) {
            usleep(50000);
            unsigned n=load_counter(&frames);
            if (prev!=n) { stale=0; prev=n; alarm(10); }
            else if (++stale>=90) break;
        }
        alarm(5);
        log("stopping, frames %u\n",frames);
        stop(d);
    }
    log("release\n");
    // close handles teardown on CT07.
    return frames?0:6;
}
