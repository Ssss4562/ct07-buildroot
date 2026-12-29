// Device diagnostics for the 32-bit ARM Bionic client. Only the separate
// probe-model executable built for qemu substitutes memory for hardware.
extern int dprintf(int, const char *, ...);
extern int openat(int, const char *, int, ...);
extern int syscall(int, ...);
extern int strcmp(const char *,const char *);
extern int strncmp(const char *,const char *,unsigned);
extern int *__errno(void);
extern int dup(int);
extern int close(int);
enum { ISP=1, SENSOR, ION };
enum { SET_DRIVER=0xc0086923, SET_PLL=0xc008693c, CHECK_ID=0x691e };
static unsigned char device[128];
static int clock_fd=-1, clocks;
#ifdef CT07_MODEL
static struct { unsigned off,len; unsigned *mem; } maps[8];
static unsigned used;
extern char *getenv(const char *);
static const unsigned offsets[] = {0,0x100,0x120,0x200,0x204,0x500,0x520,0x600,0x604,0x900,0x920,0xd20};
static void dump_regs(void) {
    for (unsigned i=0; i<used; i++)
        for (unsigned j=0; j<maps[i].len/4; j++)
            if (maps[i].mem[j])
                dprintf(2,"reg %08x=%08x\n",maps[i].off+j*4,maps[i].mem[j]);
}
#endif
int open(const char *path, int flags, unsigned mode) {
    int type = !strcmp(path,"/dev/camera-isp") ? ISP :
               !strcmp(path,"/dev/kd_camera_hw") ? SENSOR :
               !strcmp(path,"/dev/ion") ? ION : 0;
    int fd;
#ifdef CT07_MODEL
    if (type) fd=openat(-100, "/dev/null", 2);
    else
#endif
        fd=openat(-100,path,flags,mode);
    int err=*__errno();
    if ((unsigned)fd < sizeof device) device[fd]=type;
    if (!strncmp(path, "/dev/",5) && strcmp(path,"/dev/pmsg0"))
        dprintf(2,"open %s fd=%d errno=%d\n",path,fd,fd<0?err:0);
    *__errno()=err;
    return fd;
}
int __open_2(const char *path,int flags) { return open(path,flags,0); }
void *mmap(void *addr,unsigned len,int prot,int flags,int fd,unsigned off) {
    int camera=(unsigned)fd<sizeof device && device[fd]==ISP;
    if (camera) dprintf(2,"map %08x len=%x\n",off,len);
#ifdef CT07_MODEL
    if (camera) {
        // Both views of SENINF alias in the hardware. Use anonymous memory
        // and a placement hint, never a fixed mapping or a real device.
        if (off==0x15008000 && len==0x4000 && used && maps[0].off==0x15000000 &&
            maps[0].len==0xc000) return maps[0].mem+0x8000/4;
        if (off==0x15000000 && len==0xa000) len=0xc000;
        addr=(void*)off;
        flags=0x22;
        fd=-1;
    }
#endif
    void *result=(void*)syscall(192,addr,len,prot,flags,fd,fd<0?0:off>>12);
#ifdef CT07_MODEL
    if (camera && addr!=result) dprintf(2,"Warning: model relocated\n");
    if (camera && off==0x15000000 && len==0xc000 && result!=(void*)-1 &&
        getenv("SENINF_ONES")) {
        for (unsigned j=0; j<sizeof offsets/sizeof offsets[0];j++)
            ((unsigned*)result)[(0x8000+offsets[j])/4]=~0u;
        dprintf(2,"model initialized\n");
    }
    if (camera && used<8 && result!=(void*)-1)
        maps[used++]=(typeof(maps[0])){off,len,result};
#endif
    return result;
}
int ioctl(int fd, unsigned cmd, void *arg) {
    int type=(unsigned)fd<sizeof device ? device[fd] : 0;
    if (!type) return syscall(54,fd,cmd,arg);
    unsigned *p=arg;
#ifdef CT07_MODEL
    static int dumped;
    if (type==SENSOR && cmd==CHECK_ID && !dumped++) dump_regs();
#endif
    dprintf(2,"ioctl fd=%d %08x",fd,cmd);
    int pll=type==SENSOR && cmd==SET_PLL && p;
    int enable=pll && *(unsigned char*)p;
    if (pll) dprintf(2," on=%d group=%u",enable,p[1]);
    if (type==SENSOR && cmd==SET_DRIVER && p) {
        dprintf(2," %08x %08x",p[0],p[1]);
        // The HAL uses 0xff to denote an absent sensor after failed discovery.
        if ((p[0]&65535)>1 || (p[1]&65535)>1) {
            dprintf(2," no driver\n");
            *__errno()=5;
            return -1;
        }
    }
    if (pll && clock_fd<0) clock_fd=dup(fd);
    if (pll && (clock_fd<0 || (!enable && !clocks))) {
        dprintf(2," unpaired clock request\n");
        *__errno()=5;
        return -1;
    }
#ifdef CT07_MODEL
    int rc = cmd==CHECK_ID ? -1 : 0;
    int err = rc ? 5 : 0;
    dprintf(2," model=%d\n",rc);
#else
    int rc=syscall(54,fd,cmd,arg);
    int err=*__errno();
    dprintf(2," rc=%d errno=%d\n",rc,rc<0?err:0);
#endif
    if (!rc && pll) clocks+=enable?1:-1;
    *__errno()=err;
    return rc;
}
// The kernel's CAMERA_HW_Release does not balance clk_prepare_enable.
int release_clocks(void) {
    unsigned stop[2]={0,1};
    while (clocks>0) {
#ifndef CT07_MODEL
        if (syscall(54,clock_fd,SET_PLL,stop)) return -1;
#endif
        clocks--;
        dprintf(2,"CT07: PLL release, remaining=%d\n",clocks);
    }
    if (clock_fd>=0) close(clock_fd);
    return 0;
}
