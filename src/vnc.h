#pragma once
#include <grp.h>
#include <arpa/inet.h>
#include <net/if.h>
static int vnc_wifi=1;
static char vnc_addr[INET_ADDRSTRLEN],vnc_label[64];
static int wlan_address(char *address) {
    if(readnum("/sys/class/net/wlan0/carrier",0)!=1)return 0;
    int s=socket(AF_INET,SOCK_DGRAM|SOCK_CLOEXEC,0);
    if(s<0)return 0;
    struct ifreq req={.ifr_name="wlan0"};
    struct sockaddr_in addr;
    int ok=ioctl(s,SIOCGIFADDR,&req)==0;
    close(s);
    if(!ok)return 0;
    memcpy(&addr,&req.ifr_addr,sizeof addr);
    return addr.sin_addr.s_addr && inet_ntop(AF_INET,&addr.sin_addr,address,INET_ADDRSTRLEN);
}
static int vnc_same_network(void){
    char ip[INET_ADDRSTRLEN];
    return wlan_address(ip) && !strcmp(ip,vnc_addr);
}
static const char *vnc_endpoint(void){
    char ip[INET_ADDRSTRLEN];
    if(!vnc_wifi)return "USB 127.0.0.1:5900";
    if(!wlan_address(ip))return "Нет сети Wi-Fi";
    snprintf(vnc_label,sizeof vnc_label,"%s:5900",ip);
    return vnc_label;
}
#include <sys/prctl.h>
#include <sys/socket.h>
static int vnc_fd=-1,vnc_auth,vnc_ready;
static pid_t vnc_pid;
static struct vnc_frame { uint16_t pix[H][W]; uint32_t sequence; } *vnc_shared;
static void vnc_stop(void) {
    if(vnc_fd>=0)close(vnc_fd);
    if(vnc_pid>0)kill(vnc_pid,SIGKILL);
    if(vnc_shared)munmap(vnc_shared,sizeof *vnc_shared);
    vnc_fd=-1;
    vnc_pid=vnc_ready=vnc_auth=0;
    vnc_shared=NULL;
}
static int vnc_begin(const char *password) {
    if(!real || !physical_key)return 0;
    if(vnc_wifi){
        if(!wlan_address(vnc_addr))return 0;
    }else{
        if(readnum("/run/usb-mode",0)!=4)return 0;
        strcpy(vnc_addr,"127.0.0.1");
    }
    size_t n=strlen(password);
    if(n>8)return 0;
    vnc_stop();
    char tmp[]="/run/ct07-vnc.XXXXXX";
    int fd=mkstemp(tmp);
    if(fd<0)return 0;
    unlink(tmp);
    if(ftruncate(fd,sizeof *vnc_shared)){close(fd);return 0;}
    void *p=mmap(NULL,sizeof *vnc_shared,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    if(p==MAP_FAILED){close(fd);return 0;}
    vnc_shared=p;
    int pair[2];
    if(socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,pair)){close(fd);vnc_stop();return 0;}
    pid_t parent=getpid(),pid=fork();
    if(!pid) {
        if(dup2(pair[1],0)<0 || dup2(fd,3)<0 || fcntl(3,F_SETFD,0))_exit(125);
        for(int i=4;i<4096;i++)close(i);
        if(chdir("/")||setgroups(0,NULL)||setgid(3003)||setuid(11014)||
           prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0)||prctl(PR_SET_PDEATHSIG,SIGKILL)||parent!=getppid())_exit(126);
        execl("/usr/bin/ct07-vnc","ct07-vnc",vnc_addr,(char *)0);
        _exit(127);
    }
    close(fd);
    close(pair[1]);
    vnc_pid=pid;
    vnc_fd=pair[0];
    char buf[9];
    buf[0]=n?2:1;
    memcpy(buf+1,password,n);
    int ok=pid>0 && send(vnc_fd,buf,n+1,MSG_NOSIGNAL)==(ssize_t)n+1;
    explicit_bzero(buf,sizeof buf);
    if(!ok)vnc_stop();
    else vnc_auth=n>0;
    return ok;
}
static int vnc_private(void) {
    return qr_mode() || page==HAPP || page==VPN_SERVERS || page==SHELL || page==SHELL_CONFIRM || page==ADB_TRUST || page==ADB_FORGET ||
           chrome_app==WEB_TG || chrome_app==WEB_MAX || page==DEVICE_ID || page==LOCK || (page==EDITOR && (editing==8 || editing==5));
}
static void vnc_publish(void) {
    if(!vnc_shared)return;
    if(vnc_private())memset(vnc_shared->pix,0,sizeof vnc_shared->pix);
    else for(int y=0;y<H;y++)for(int x=0;x<W;x++){
        unsigned c=fb[y][x];
        vnc_shared->pix[y][x]=((c>>8)&0xf800)|((c>>5)&0x7e0)|((c>>3)&31);
    }
    vnc_shared->sequence++;
}
