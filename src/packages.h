#pragma once
// Only the factory catalog supplies executable code. Installed entries share
// the original inodes, outside the storage exposed by MTP.
#ifndef PACKAGE_ROOT
#define PACKAGE_ROOT "/ct07-system"
#endif
#define PACKAGE_DIR PACKAGE_ROOT "/ct07-apps"
#define PIPE_ENTRY PACKAGE_DIR "/notpipe"
#ifdef CTAPP_BUNDLE
enum { SAMPLE_COUNT=3 };
#else
enum { SAMPLE_COUNT=0 };
#endif
enum { PIPE_ID=CLIENT_COUNT, SAMPLE_ID=PIPE_ID+1, PKG_COUNT=SAMPLE_ID+SAMPLE_COUNT };
static int pkg_rows[PKG_COUNT], pkg_selected;
static const char *pkg_title(int i) {
    if (i>=SAMPLE_ID) return (const char *[]){"DoomGeneric","Buildroot","Monitor"}[i-SAMPLE_ID];
    return i==PIPE_ID ? "notPipe (YouTube)" : tr(client_names[i]);
}
static const char *pkg_source(int i) {
    if (i>=SAMPLE_ID) return "/proc/self/exe";
    return i==PIPE_ID ? PACKAGE_ROOT "/ct07-art/notpipe/launch"
                      : PACKAGE_ROOT "/os/current/usr/bin/ct07-clients";
}
static const char *pkg_entry(int i) {
    static char buf[128];
    if (i>=SAMPLE_ID) {
        snprintf(buf,sizeof buf,PACKAGE_DIR "/.disabled-%d",i-SAMPLE_ID);
        return buf;
    }
    snprintf(buf,sizeof buf, PACKAGE_DIR "/%s",i==PIPE_ID?"notpipe":client_args[i]);
    return buf;
}
static int pkg_installed(int i) {
    struct stat a,b;
    if (i>=SAMPLE_ID) return lstat(pkg_entry(i),&a)<0 && errno==ENOENT;
    return !lstat(pkg_entry(i),&a) && S_ISREG(a.st_mode) && !stat(pkg_source(i),&b)
        && a.st_dev==b.st_dev && a.st_ino==b.st_ino;
}
static int pkg_install(int i) {
    if (i>=SAMPLE_ID) return !unlink(pkg_entry(i)) || errno==ENOENT;
    if (access(pkg_source(i),X_OK)) return 0;
    const char *temp=PACKAGE_DIR "/.new";
    unlink(temp);
    if (link(pkg_source(i),temp)) return 0;
    if (!rename(temp,pkg_entry(i))) return 1;
    unlink(temp);
    return 0;
}
// Removing a built-in sample hides it until the user reinstalls it.
static int pkg_remove(int i) {
    if (i<SAMPLE_ID) return !unlink(pkg_entry(i));
    int fd=open(pkg_entry(i),O_WRONLY|O_NOFOLLOW|O_CREAT|O_EXCL|O_CLOEXEC,0600);
    if (fd<0) return 0;
    return !close(fd);
}
static void pkg_init(void) {
    if (mkdir(PACKAGE_DIR,0755) && errno!=EEXIST) return;
    int dir=open(PACKAGE_DIR,O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC|O_RDONLY);
    if (dir<0) return;
    struct stat st;
    if (!fstat(dir,&st) && st.st_uid==getuid() && !fchmod(dir,0755)) {
        int first=faccessat(dir,".ready",F_OK,0)<0,ok=1;
        for(int i=0;i<SAMPLE_ID;i++) {
            // Refresh existing links after an atomic replacement of the worker.
            if (!access(pkg_source(i),X_OK) && (first || !access(pkg_entry(i),F_OK)) &&
                !pkg_installed(i) && !pkg_install(i)) ok=0;
        }
        if(first && ok){
            int fd=openat(dir,".ready",O_CREAT|O_EXCL|O_WRONLY,0600);
            if(fd>=0)close(fd);
        }
        fsync(dir);
    }
    close(dir);
}
