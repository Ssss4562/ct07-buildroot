#pragma once
#include <grp.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#define CLIENT_BIN "/usr/bin/ct07-clients"
#define CLIENT_STORE "/ct07-system/ct07-accounts"
static int client_fd=-1,client_id,client_count,client_sel,client_top,client_detail;
static pid_t client_pid;
// The editor owns this open file independently of subsequent directory scans.
static int reply_fd=-1, reply_sending;
static struct stat reply_stat;
static unsigned char reply_thumb[160][120][3];
static void reply_detach(void){
    if(reply_fd>=0){
        close(reply_fd);
        reply_fd=-1;
        explicit_bzero(reply_thumb,sizeof reply_thumb);
    }
    reply_sending=0;
}
static int client_pending, client_hit;
static const char *const client_names[]={"4PDA","MAX","Telegram","Яндекс Музыка","ICQ · KICQ"};
static const char *const client_args[]={"4pda","max","telegram","music","icq"};
enum { CLIENT_COUNT=sizeof client_args/sizeof client_args[0] };
_Static_assert(CLIENT_COUNT==sizeof client_names/sizeof client_names[0],"client menu");
static char client_data[57344],*client_rows[160],client_mode;
static void client_screen(void);
static void client_key(char);
static void client_update(void);
static int client_private(void){return client_fd>=0;}
static int client_manual_code(void){
    return client_id==3 && client_mode=='B' && client_count==1 && !strcmp(client_rows[0],"CODE");
}
static int client_dir=-1;
static char client_part[72];
static void client_cleanup(void){
    if(client_dir>=0){unlinkat(client_dir,client_part,0);close(client_dir);client_dir=-1;}
}
static void client_close(void){
    reply_detach();
    client_cleanup();
    if(client_fd>=0)close(client_fd);
    if(client_pid>0)kill(client_pid,SIGKILL);
    client_hit=client_pending=client_pid=client_count=client_sel=client_top=client_detail=client_mode=0;
    client_fd=-1;
    explicit_bzero(client_data,sizeof client_data);
}
static void client_request(char k,const char *value){
    char buf[420];
    size_t n=strlen(value);
    if(n>=sizeof buf)return;
    buf[0]=k;
    memcpy(buf+1,value,n);
    if(send(client_fd,buf,n+1,MSG_DONTWAIT|MSG_NOSIGNAL)==(ssize_t)n+1)
        client_mode=0;
    explicit_bzero(buf,sizeof buf);
}
