// TWRP update-binary. Only the exact stored payloads in the original ZIP are valid.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <linux/fs.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>
#include <mbedtls/sha256.h>

struct chunk { unsigned offset, length, fill; }; // offset 0 means repeated word
struct component { const char *path, *hash; void *bytes; size_t len; };
struct payload {
    const char *name, *block, *hash;
    unsigned start, sectors, offset, length;
    const struct chunk *chunks;
    int fd;
};
#include "images.h"
static int out=1, archive, started;
static unsigned char buf[262144], check[sizeof buf];
static char dir[]="/tmp/ct07-XXXXXX";

static void fail(const char *msg) {
    dprintf(out,"ui_print ERROR: %s\nui_print %s\n",msg,
        started ? "Incomplete install. Stay in recovery and restore backup." : "No partitions flashed.");
    exit(1);
}
#define require(ok,msg) do { if (!(ok)) fail(msg); } while (0)
static void read_at(int fd, void *b, size_t n, off_t pos) {
    while (n) {
        ssize_t got=pread(fd,b,n,pos);
        if (got<0 && errno==EINTR) continue;
        require(got>0,"Read failed");
        b=(char *)b+got; pos+=got; n-=got;
    }
}
static void write_at(int fd, const void *b, size_t n, off_t pos) {
    while (n) {
        ssize_t sent=pwrite(fd,b,n,pos);
        if (sent<0 && errno==EINTR) continue;
        require(sent>0,"Write failed");
        b=(const char *)b+sent; pos+=sent; n-=sent;
    }
}
static void verify(int fd, unsigned pos, unsigned len, const char *expected, const char *name) {
    mbedtls_sha256_context ctx;
    unsigned char hash[32];
    char hex[65];
    mbedtls_sha256_init(&ctx);
    require(!mbedtls_sha256_starts(&ctx,0),"SHA-256 init");
    while (len) {
        unsigned n=len>sizeof buf ? sizeof buf : len;
        read_at(fd,buf,n,pos);
        require(!mbedtls_sha256_update(&ctx,buf,n),"SHA-256 update");
        pos+=n; len-=n;
    }
    require(!mbedtls_sha256_finish(&ctx,hash),"SHA-256 finish");
    mbedtls_sha256_free(&ctx);
    for (int i=0;i<32;i++) sprintf(hex+2*i,"%02x",hash[i]);
    require(!strcmp(hex,expected),name);
}
static int contains(const char *file, const char *line) {
    char buf[512];
    FILE *f=fopen(file,"r");
    if (!f) return 0;
    int ok=0;
    while (fgets(buf,sizeof buf,f)) {
        buf[strcspn(buf,"\r\n")]=0;
        if (!strcmp(line,buf)) { ok=1; break; }
    }
    fclose(f);
    return ok;
}
static int attr(const char *block, const char *key, const char *value) {
    char path[128];
    snprintf(path,sizeof path,"/sys/class/block/%s/%s",block,key);
    return contains(path,value);
}
static int device(const char *block, dev_t dev) {
    char id[64];
    snprintf(id,sizeof id,"%u:%u",major(dev),minor(dev));
    return attr(block,"dev",id);
}
static void validate(struct payload *p) {
    char value[64];
    const char *b=p->block+strlen("/dev/block/");
    snprintf(value,sizeof value,"PARTNAME=%s",p->name);
    require(attr(b,"uevent",value),"Unexpected partition name");
    snprintf(value,sizeof value,"%u",p->sectors);
    require(attr(b,"size",value),"Unexpected partition size");
    snprintf(value,sizeof value,"%u",p->start);
    require(attr(b,"start",value),"Unexpected partition start");
    p->fd=open(p->block,O_RDWR|O_EXCL|O_CLOEXEC);
    struct stat s;
    uint64_t bytes;
    require(p->fd>=0,"Partition busy. Disable MTP and unmount System and Data.");
    require(!fstat(p->fd,&s) && S_ISBLK(s.st_mode) && device(b,s.st_rdev)
        && !ioctl(p->fd,BLKGETSIZE64,&bytes) && bytes==512ULL*p->sectors,"Block device mismatch");
}
static void hardware_files(int restore) {
    size_t left=50*1024*1024;
    require(!mount(system_image.block,dir,"ext4",MS_NODEV|MS_NOSUID|MS_NOEXEC|
        (restore?0:MS_RDONLY),restore?NULL:"noload"),"Cannot mount system ext4");
    require(!chdir(dir),"Cannot enter system");
    for (struct component *c=hardware;c->path;c++) {
        int fd=open(c->path,O_NOFOLLOW|(restore ? O_RDWR|O_CREAT|O_EXCL : O_RDONLY|O_NONBLOCK),0600);
        require(fd>=0,c->path);
        if (restore) {
            write_at(fd,c->bytes,c->len,0);
            require(!fchmod(fd,strcmp(c->path,"bin/linker")?0644:0755) && !fsync(fd),c->path);
            free(c->bytes);
        } else {
            struct stat s;
            require(!fstat(fd,&s) && S_ISREG(s.st_mode) && s.st_size>0 && s.st_size<=left,c->path);
            c->len=s.st_size;
            left-=c->len;
            c->bytes=malloc(c->len);
            require(c->bytes,"Insufficient RAM for firmware");
            read_at(fd,c->bytes,c->len,0);
        }
        verify(fd,0,c->len,c->hash,c->path);
        require(!close(fd),"Close failed");
    }
    require(!chdir("/") && !umount(dir),"Cannot unmount system");
}
static void flash(struct payload *p) {
    dprintf(out,"ui_print Writing and checking %s\n",p->name);
    started=1;
    unsigned goal=p->chunks[0].length;
    if (p!=&boot_image) goal=p->sectors*512U;
    for (int pass=0;pass<2;pass++) {
        unsigned pos=0, step=0;
        for (const struct chunk *c=p->chunks;c->length;c++) {
            if (!c->offset) for (unsigned j=0;j<sizeof buf;j+=4) memcpy(buf+j,&c->fill,4);
            for (unsigned i=0;i<c->length;) {
                unsigned n=c->length-i;
                if (n>sizeof buf) n=sizeof buf;
                if (c->offset) read_at(archive,buf,n,c->offset+i);
                if (pass) {
                    read_at(p->fd,check,n,pos);
                    require(!memcmp(buf,check,n),"Readback differs");
                } else write_at(p->fd,buf,n,pos);
                i+=n; pos+=n;
                if ((uint64_t)pos*10 >= (uint64_t)goal*(step+1)) {
                    step++;
                    dprintf(out,"ui_print %s %s %u%%\n",p->name,pass?"check":"write",step*10);
                }
            }
        }
        require(pos==goal && !fsync(p->fd),"Partition sync failed");
    }
    require(!close(p->fd),"Partition close failed");
}
int main(int argc,char **argv) {
    int test=argc==3 && !strcmp(argv[1],"--check-zip");
    if (!test) {
        if (argc!=4 || (strcmp(argv[1],"3") && strcmp(argv[1],"2")) || geteuid()!=0) return 2;
        out=atoi(argv[2]);
        if (out<=0 || fcntl(out,F_GETFD)<0) return 2;
    }
    dprintf(out,"ui_print CT07 Linux - FULL WIPE of system and userdata\nui_print Checking ZIP...\n");
    archive=open(argv[argc-1],O_RDONLY|O_CLOEXEC);
    struct stat st;
    require(archive>=0 && !fstat(archive,&st) && S_ISREG(st.st_mode),"Cannot read ZIP");
    struct payload *parts[]={&system_image,&userdata_image,&boot_image};
    for (int i=0;i<3;i++) {
        struct payload *p=parts[i];
        verify(archive,p->offset,p->length,p->hash,"Bad image checksum or repacked ZIP");
    }
    if (test) return 0;
    require(contains("/default.prop","ro.product.model=CT07") &&
        contains("/default.prop","ro.product.brand=Ctyon") &&
        contains("/default.prop","ro.product.device=bd6737t_35g_a_m0") &&
        contains("/default.prop","ro.board.platform=mt6737t"),"Unsupported device or recovery");
    require(device("mmcblk1p1",st.st_dev)||device("mmcblk1",st.st_dev),"Install from external microSD only");
    require(mkdtemp(dir),"No temporary directory");
    for (int i=0;i<3;i++) validate(parts[i]);
    require(!close(system_image.fd),"Cannot release system");
    dprintf(out,"ui_print Checking stock CT07 firmware and camera libraries\n");
    hardware_files(0);
    validate(&system_image);
    flash(&system_image);
    hardware_files(1);
    flash(&userdata_image);
    flash(&boot_image);
    rmdir(dir);
    sync();
    dprintf(out,"ui_print Installed. Reboot System without any further wipes.\n");
    return 0;
}
