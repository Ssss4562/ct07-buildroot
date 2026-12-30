// Run from the installed notPipe directory. A test URL must pass the normal allowlist.
#include <arpa/inet.h>
#include <assert.h>
#include <poll.h>
#include <stdio.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
int main(int argc,char **argv) {
    assert(argc==2);
    alarm(40);
    int p[2];
    assert(!socketpair(AF_UNIX,SOCK_STREAM,0,p));
    pid_t child=fork();
    assert(child>=0);
    if(!child){
        close(p[0]);
        dup2(p[1],0);
        dup2(p[1],1);
        close(p[1]);
        execl("./media","media","silent",(char*)0);
        _exit(1);
    }
    close(p[1]);
    int fd=p[0],frames=0,paused=0;
    dprintf(fd,"V%s\n",argv[1]);
    for(;;){
        int code;
        assert(recv(fd,&code,4,MSG_WAITALL)==4);
        code=ntohl(code);
        if(code<=-100 || code==-6) continue;
        if(code<=0){
            assert(code==-3 && frames>=5 && paused);
            break;
        }
        unsigned w=code>>16,h=code&65535;
        char buf[240*230*2+4];
        size_t n=4+w*h*2;
        assert(w<=240 && h<=230 && recv(fd,buf,n,MSG_WAITALL)==(ssize_t)n);
        if(++frames==2){
            assert(write(fd,"p",1)==1);
            usleep(180000);
            struct pollfd poller={fd,POLLIN,0};
            paused=poll(&poller,1,350)==0;
            assert(write(fd,"p",1)==1);
        }
        if(frames==5)assert(write(fd,"!",1)==1);
    }
    close(fd);
    int status;
    assert(waitpid(child,&status,0)==child && status==0);
    puts("Stream pause, resume and cancel OK");
}
