#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sched.h>
#include <sys/stat.h>
#include <sys/mount.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <grp.h>
#include <signal.h>
#include <errno.h>
#include <string.h>
#define ROOT "/ct07-system/ct07-online/web"
#define BIN "/usr/lib/chromium/chromium-headless-shell"
static int startup_error(unsigned char step) {
    unsigned char msg[]={'!',step};
    (void)write(0,msg,sizeof msg);
    return 125;
}
#define CHECK(x) do { if ((x)<0) return startup_error(__LINE__); } while(0)
static int bind_ro(const char *s,const char *dest) {
    if (mount(s,dest,0,MS_BIND,0))return -1;
    return mount(NULL,dest,0,MS_BIND|MS_REMOUNT|MS_RDONLY|MS_NOSUID|MS_NODEV|MS_NOEXEC,0);
}
int main(int argc,char **argv) {
    pid_t parent=getppid();
    signal(SIGINT,SIG_DFL);
    signal(SIGQUIT,SIG_DFL);
    signal(SIGPIPE,SIG_IGN);
    umask(022);
    CHECK(unshare(CLONE_NEWNS));
    CHECK(mount(NULL,"/",0,MS_REC|MS_PRIVATE,0));
    CHECK(chdir(ROOT));
    CHECK(mount("tmpfs","tmp","tmpfs",MS_NODEV|MS_NOSUID,"size=48m,mode=1777"));
    CHECK(mount("tmpfs","dev","tmpfs",MS_NOSUID,"size=1m,mode=755"));
    const char *nodes[]={"/dev/null","/dev/zero","/dev/urandom","/dev/random",NULL};
    for (int i=0;nodes[i];i++) {
        struct stat st;
        CHECK(stat(nodes[i],&st));
        CHECK(mknod(nodes[i]+1,S_IFCHR|0666,st.st_rdev));
        CHECK(chmod(nodes[i]+1,0666));
    }
    CHECK(mkdir("dev/shm",0755));
    CHECK(mount("tmpfs","dev/shm","tmpfs",MS_NODEV|MS_NOSUID,"size=24m,mode=1777"));
    CHECK(bind_ro("/proc","proc"));
    if(!access("/etc/resolv.conf",R_OK))CHECK(bind_ro("/etc/resolv.conf","etc/resolv.conf"));
    CHECK(bind_ro("/etc/ssl/certs","etc/ssl/certs"));
    CHECK(chroot("."));
    CHECK(chdir("/"));
    CHECK(setgroups(0,NULL));
    CHECK(setgid(3003));
    CHECK(setuid(11012));
    CHECK(prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0));
    CHECK(prctl(PR_SET_PDEATHSIG,SIGKILL));
    if (getppid()!=parent) return startup_error(__LINE__);
    struct rlimit core={0,0};
    CHECK(setrlimit(RLIMIT_CORE,&core));
    clearenv();
    setenv("HOME","/tmp",1);
    setenv("TMPDIR","/tmp",1);
    setenv("LANG","C.UTF-8",1);
    setenv("LD_LIBRARY_PATH","/usr/lib/aarch64-linux-gnu/pulseaudio:/usr/lib/chromium",1);
    const char *args[48]={BIN,"--no-sandbox","--disable-gpu","--disable-dev-shm-usage","--user-data-dir=/tmp/user",
        "--disable-background-networking","--disable-component-update","--disable-extensions",
        "--no-first-run","--disable-breakpad","--disable-crash-reporter","--disable-sync",
        "--disable-features=Translate,MediaRouter,OptimizationHints,BackForwardCache",
        "--disable-quic","--renderer-process-limit=1","--js-flags=--max-old-space-size=64",
        "--disk-cache-size=4194304","--window-size=240,240","--blink-settings=minimumFontSize=16,minimumLogicalFontSize=16","--mute-audio",
        "--no-default-browser-check","--disable-software-rasterizer",NULL};
    int n=0;
    while(args[n])n++;
    if (argc>1 && !strcmp(argv[1],"test")) {
        args[n++]="--dump-dom";
        args[n++]="data:text/html,<p>test</p><script>document.body.innerHTML=42*2</script>";
    } else {
        int a[2],b[2];
        CHECK(pipe(a));
        CHECK(pipe(b));
        pid_t self=getpid(),pid=fork();
        CHECK(pid);
        if (pid) {
            CHECK(dup2(a[1],3));
            CHECK(dup2(b[0],4));
            for(int i=5;i<4096;i++)close(i);
            execl("/webctl","webctl",(char*)0);
            return startup_error(__LINE__);
        }
        CHECK(prctl(PR_SET_PDEATHSIG,SIGKILL));
        if(getppid()!=self)return 126;
        CHECK(dup2(a[0],3));
        CHECK(dup2(b[1],4));
        for(int i=5;i<4096;i++)close(i);
        close(0);
        CHECK(open("/dev/null",O_RDONLY));
        args[n++]="--remote-debugging-pipe";
        args[n++]="about:blank";
    }
    execv(BIN,(char *const*)args);
    perror(BIN);
    return 127;
}
