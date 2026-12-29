// Run a single 32-bit HAL client from a temporary RAM directory on CT07.
// No bind mounts, inherited environment, Android services or user storage.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <stdio.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/resource.h>
#include <unistd.h>
#include <stdlib.h>
static void fail(const char *where) { perror(where); exit(14); }
int main(int argc, char **argv) {
    const char *nodes[]={"null","zero","urandom","ion","camera-isp","kd_camera_hw","devmap","ashmem","MTK_SMI","mtk_cmdq","camera-fdvt",NULL};
    char *args[]={"/probe",NULL};
    char *env[]={"ANDROID_ROOT=/system","ANDROID_DATA=/data",NULL,NULL};
    char cwd[128];
    struct rlimit core={0,0};
    if (argc!=2 || (strcmp(argv[1],"capture") && strcmp(argv[1],"factory") && strcmp(argv[1],"r8j")) ||
        access("/etc/ct07-buildroot",F_OK) || !getcwd(cwd,sizeof cwd) ||
        strncmp(cwd,"/run/ct07-hal.",14) || strchr(cwd+14,'/')) return 13;
    if (!strcmp(argv[1],"r8j")) env[2]="LD_PRELOAD=/system/vendor/lib/libmtkshim_gui.so";
    if (setrlimit(RLIMIT_CORE,&core) || chmod(".",0755) || mkdir("dev",0755)) fail("setup");
    umask(0);
    if (chmod("dev",0755)) fail("dev");
    for (int i=0;nodes[i] && (i<8 || !strcmp(argv[1],"capture"));++i) {
        char path[64];
        struct stat st;
        snprintf(path,sizeof path,"/dev/%s",nodes[i]);
        if (stat(path,&st)) {
            if (i>=6 && errno==ENOENT) continue;
            fail(path);
        }
        if (!S_ISCHR(st.st_mode) || mknod(path+1,S_IFCHR|0660,st.st_rdev) ||
            chown(path+1,0,65534)) fail(path);
    }
    if (!strcmp(argv[1],"capture")) {
        if (mkdir("data",0700) || chown("data",65534,65534)) fail("data");
        const char *files[] = {"/proc/m4u", "/proc/mtk_cmdq"};
        for (int i=0;i<2;++i) {
            int f=open(files[i],O_RDWR);
            if (f<0 || dup2(f,90+i)<0) fail(files[i]);
            close(f);
        }
    }
    // Bionic 9 stats its executable. Provide this single link without mounting procfs.
    if (mkdir("proc",0755) || mkdir("proc/self",0755) ||
        symlink("/probe","proc/self/exe")) fail("self/exe");
    if (chroot(".") || chdir("/") || setgroups(0,NULL) || setgid(65534) ||
        setuid(65534) || prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0)) fail("isolate");
    alarm(18);
    execve(args[0],args,env);
    fail("exec probe");
}
