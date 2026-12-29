// Device integration test. The caller must supply an empty private tmpfs cwd.
#define main ui_entry
#include "../../src/phone.c"
#undef main
int main(void) {
    char cwd[128];
    if (!getcwd(cwd,sizeof cwd) || strncmp(cwd,"/run/ct07-photo.",16) ||
        access("/etc/ct07-buildroot",F_OK)) return 1;
    umask(077);
    int dir=open(".", O_DIRECTORY|O_RDONLY);
    for (int front=0;front<2;front++) {
        tick=now();
        if (!camera_begin(front)) return 2;
        int n=0,status;
        for (int i=0;i<230 && n<22;i++) {
            usleep(50000);
            tick=now();
            if (next_frame()) { n++; viewfinder(); }
        }
        int written=n>=12 && encode_still(dir,front);
        camera_end();
        if (waitpid(cam_pid,&status,0)<0) return 3;
        cam_pid=0;
        printf("slot=%d preview=%d jpeg=%d exit=%d\n",front,n,written,status);
        if (!written || status) return 4;
    }
    return 0;
}
