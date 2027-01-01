// CT Apps 2. A separate unprivileged process handles read-only requests.
// Lua remains in an empty chroot even when network access was granted.
#include <curl/curl.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <poll.h>
#include <errno.h>

static int caps, service=-1, delay, calls, online;
struct request { int op; char arg[1024]; };
struct reply { int status, used; char data[32768]; };

static size_t append_body(char *ptr, size_t size, size_t count, void *ctx) {
    struct reply *r=ctx;
    size_t n=size*count;
    if (n>sizeof r->data-r->used) return 0;
    memcpy(r->data+r->used,ptr,n);
    r->used+=n;
    return n;
}
static void https_get(const char *url, struct reply *r) {
    if (strncmp(url,"https://",8)) return;
    CURL *c=curl_easy_init();
    if (!c) return;
    curl_easy_setopt(c,CURLOPT_URL,url);
    curl_easy_setopt(c,CURLOPT_PROTOCOLS_STR,"https");
    curl_easy_setopt(c,CURLOPT_CAINFO,"/etc/ssl/certs/ca-certificates.crt");
    curl_easy_setopt(c,CURLOPT_USERAGENT,"SymLinux/CTApps2");
    curl_easy_setopt(c,CURLOPT_TIMEOUT,8L);
    curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT,5L);
    curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,append_body);
    curl_easy_setopt(c,CURLOPT_WRITEDATA,r);
    if (curl_easy_perform(c)==CURLE_OK) {
        long code=0;
        curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&code);
        r->status=code;
    }
    curl_easy_cleanup(c);
}
static void read_result(int fd, struct reply *r) {
    if (fd<0) return;
    while ((size_t)r->used<sizeof r->data) {
        ssize_t n=read(fd,r->data+r->used,sizeof r->data-r->used);
        if (n<=0) { r->status=n==0; break; }
        r->used+=n;
    }
    close(fd);
}
static void diagnostic(const char *name, struct reply *r) {
    static const char *const cmds[][3]={
        {"uname -a","uname","-a"},{"uptime","uptime",NULL},{"free","free",NULL},
        {"df -h","df","-h"},{"ls /usr/bin","ls","/usr/bin"},{"id","id",NULL}
    };
    for (unsigned i=0;i<sizeof cmds/sizeof *cmds;i++) if (!strcmp(name,cmds[i][0])) {
        int f[2], st;
        if (pipe2(f,O_CLOEXEC)) return;
        pid_t p=fork();
        if (!p) {
            if (dup2(f[1],1)<0) _exit(1);
            execl("/bin/busybox","busybox",cmds[i][1],cmds[i][2],(char*)NULL);
            _exit(127);
        }
        close(f[1]);
        read_result(f[0],r);
        if (p<0 || waitpid(p,&st,0)!=p || !WIFEXITED(st) || WEXITSTATUS(st)) r->status=0;
        return;
    }
}
static void serve(int fd) {
    close(0);
    close(3);
    if (chdir("/") || (!geteuid() && (setgroups(0,NULL) || setgid(caps&CTA_NET?3003:11017) ||
        setuid(11017)))) _exit(1);
    clearenv();
    struct request q;
    while (recv(fd,&q,sizeof q,MSG_TRUNC)==sizeof q) {
        alarm(10);
        struct reply r={0};
        q.arg[sizeof q.arg-1]=0;
        if (q.op==CTA_FS && (caps&CTA_FS)) {
            const char *paths[]={"/etc/os-release","/proc/version","/proc/uptime",
                "/proc/meminfo","/proc/cpuinfo","/sys/class/power_supply/battery/capacity",NULL};
            for (int i=0;paths[i];i++) if (!strcmp(q.arg,paths[i]))
                read_result(open(paths[i],O_RDONLY|O_CLOEXEC),&r);
        } else if (q.op==CTA_NET && (caps&CTA_NET)) https_get(q.arg,&r);
        else if (q.op==CTA_CMD && (caps&CTA_CMD)) diagnostic(q.arg,&r);
        if (send(fd,&r,sizeof r,MSG_NOSIGNAL)!=sizeof r) break;
        alarm(0);
    }
    _exit(0);
}
static int start_service(void) {
    int pair[2];
    if (!(caps&(CTA_FS|CTA_NET|CTA_CMD))) return 0;
    if (socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,pair)) return -1;
    pid_t p=fork();
    if (p<0) return -1;
    if (!p) { close(pair[0]); serve(pair[1]); }
    close(pair[1]);
    service=pair[0];
    return 0;
}
static int request(lua_State *L,int op) {
    size_t len;
    const char *s=luaL_checklstring(L,1,&len);
    struct request q={.op=op};
    struct reply r;
    if (!(caps&op) || len>=sizeof q.arg || strlen(s)!=len) {
        lua_pushnil(L); lua_pushstring(L,"denied"); return 2;
    }
    if (++calls>8 || (op==CTA_NET && online++)) {
        lua_pushnil(L); lua_pushstring(L,"limit"); return 2;
    }
    memcpy(q.arg,s,len);
    if (op==CTA_NET) alarm(11);
    int ok=send(service,&q,sizeof q,MSG_NOSIGNAL)==sizeof q &&
        recv(service,&r,sizeof r,MSG_TRUNC)==sizeof r && r.status && (unsigned)r.used<=sizeof r.data;
    if (op==CTA_NET) alarm(1);
    if (!ok) { lua_pushnil(L); lua_pushstring(L,"unavailable"); return 2; }
    lua_pushlstring(L,r.data,r.used);
    lua_pushinteger(L,r.status);
    return 2;
}
static int http_get(lua_State *L) { return request(L,CTA_NET); }
static int readfile(lua_State *L) { return request(L,CTA_FS); }
static int console(lua_State *L) { return request(L,CTA_CMD); }
static int terminal(lua_State *L) {
    if (caps&CTA_CMD) packet.terminal=1;
    lua_pushboolean(L,packet.terminal);
    return 1;
}
static int beep(lua_State *L) {
    if (caps&CTA_SOUND) {
        packet.hz=number(L,1,100,3000);
        packet.ms=number(L,2,20,400);
    }
    lua_pushboolean(L,packet.ms!=0);
    return 1;
}
static int doom(lua_State *L) {
    const char *name=luaL_checkstring(L,1);
    if (caps&CTA_DOOM)
        packet.game=!strcmp(name,"doom.wad")?1:!strcmp(name,"doom2.wad")?2:0;
    lua_pushboolean(L,packet.game!=0);
    return 1;
}
static int after(lua_State *L) { delay=number(L,1,33,60000); return 0; }
static void api2(lua_State *L) {
    lua_register(L,"https_get",http_get);
    lua_register(L,"readfile",readfile);
    lua_register(L,"console",console);
    lua_register(L,"terminal",terminal);
    lua_register(L,"beep",beep);
    lua_register(L,"doom",doom);
    lua_register(L,"after",after);
}
