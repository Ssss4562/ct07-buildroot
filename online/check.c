#define main main_ct07
#include "../src/phone.c"
#undef main
#include <arpa/inet.h>
#include <assert.h>
static int waitkey(char c){
    struct pollfd p={vnc_fd,POLLIN,0};
    char key;
    return poll(&p,1,6000)>0 && recv(vnc_fd,&key,1,0)==1 && key==c;
}
static void rfb(void){
    go(DEVELOPERS);
    sel=1;
    press('o');
    assert(page==VNC_PANEL);
    for (int i=0;i<3;i++){
        if(i==2){sel=1;press('o');}
        else{
            sel=0;press('o');assert(page==EDITOR && editing==8);
            strcpy(entry,i?"Test245":"First123");press('o');
        }
        assert(page==VNC_PANEL && waitkey('+'));
        vnc_ready=1;
        render();
        vnc_publish();
        puts("READY");fflush(stdout);
        assert(waitkey('U'));
        char buf[32];
        struct pollfd test={vnc_fd,POLLIN,0};
        assert(poll(&test,1,5000)>0 && recv(vnc_fd,buf,sizeof buf,0)==6 && !memcmp(buf,"Phello",6));
        puts("key OK");fflush(stdout);
    }
    sel=2;press('o');assert(vnc_fd<0);
    puts("VNC OK");
}
static void page_test(void){
    int s=socket(AF_INET,SOCK_STREAM|SOCK_CLOEXEC,0);
    struct sockaddr_in a={.sin_family=AF_INET,.sin_addr.s_addr=htonl(INADDR_LOOPBACK)};
    socklen_t l=sizeof a;
    assert(!bind(s,(void*)&a,l)&&!listen(s,5)&&!getsockname(s,(void*)&a,&l));
    int pid=fork();
    if(!pid){
        alarm(30);
        const char data[]="HTTP/1.0 200 OK\r\nContent-Type: text/html\r\nConnection: close\r\n\r\n"
          "<meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
          "<body style='margin:0;background:#f00000'><input id=t style='position:fixed;top:40%;width:100%;height:20%;font-size:22px'>"
          "<p style='color:white;font:10px sans-serif'>Мелкий текст сайта. Проверка букв и цифр 0123456789.</p>"
          "<div id=marker style='position:fixed;bottom:0;left:0;width:100%;height:10%'></div>"
          "<style>@media(width:200px){#marker{background:lime}}@media(width:160px){#marker{background:red}}@media(width:300px){#marker{background:yellow}}</style>"
          "<script>t.onclick=()=>document.body.style.background='#00ff00';t.oninput=()=>{if(t.value=='hello')document.body.style.background='#0000ff'}</script>";
        for(;;){
            int c=accept(s,NULL,NULL);char b[2048];
            struct timeval tv={.tv_sec=1};setsockopt(c,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv);
            if(read(c,b,sizeof b)>0)write(c,data,sizeof data-1);
            close(c);
        }
    }
    assert(pid>0);
    close(s);
    char url[64];
    snprintf(url,sizeof url,"http://127.0.0.1:%d/",ntohs(a.sin_port));
    go(BROWSER);
    visit(url,1);
    assert(page==CHROME_CONFIRM);
    press('o');
    assert(page==CHROMIUM);
    int stage=0;
    for(int i=0;i<60 && stage<3;i++){
        struct pollfd p={chrome_fd,POLLIN,0};
        assert(poll(&p,1,20000)>0);
        chrome_update();assert(chrome_ready);
        int c=chrome_frame.pix[90][2];
        printf("colour=%x pid=%d fd=%d\n",c,chrome_pid,chrome_fd);
        if(!stage && (c&0xf800)>0xc000 && (c&31)<3){
            puts("load OK");press('o');stage++;
        } else if(stage==1 && (c&0x7e0)>0x600 && (c&31)<3){
            puts("click OK");press('1');assert(page==EDITOR && editing==7);
            strcpy(entry,"hello");press('o');stage++;
        } else if(stage==2 && (c&31)>24 && !(c&0xf800)){
            puts("input OK");stage++;
        }
        fflush(stdout);
    }
    for(int z=0;z<4;z++) {
        int expected[]={0x001f,0x07e0,0xf800,0xffe0};
        if(z)press('9');
        assert(chrome_zoom==z);
        for(int i=0;i<12 && chrome_frame.pix[230][30]!=expected[z];i++){
            struct pollfd p={chrome_fd,POLLIN,0};
            assert(poll(&p,1,6000)>0);
            chrome_update();assert(chrome_ready);
        }
        assert(chrome_frame.pix[230][30]==expected[z]);
        render();
        char path[64];
        snprintf(path,sizeof path,"/run/web-check-%d.ppm",z);
        FILE *fp=fopen(path,"wb");assert(fp);ppm(fp);fclose(fp);
        printf("Zoom %s OK\n",chrome_scale[z]);fflush(stdout);
    }
    render();
    FILE *f=fopen("/run/web-click.ppm","wb");ppm(f);fclose(f);
    press('e');kill(pid,SIGTERM);
    assert(stage==3 && chrome_fd<0 && page==HOME);
    puts("Chromium OK");
}
int main(int argc,char **argv){
    alarm(55);
    signal(SIGPIPE,SIG_IGN);
    real=physical_key=1;
    tick=now();
    wallpaper();
    if(argc==2 && !strcmp(argv[1],"vnc")){vnc_wifi=0;rfb();}
    else if(argc==2 && !strcmp(argv[1],"wifi"))rfb();
    else page_test();
}
