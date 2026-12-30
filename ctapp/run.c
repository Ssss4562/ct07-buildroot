// Only the private SOCK_SEQPACKET channel (0) and one read-only source (3)
// are provided by the UI. Never load native modules or precompiled Lua.
#define _GNU_SOURCE
#include <grp.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
#include "protocol.h"

static char source[CTA_SIZE+1];
static struct cta_frame frame;
static void budget(lua_State *L, lua_Debug *ar) {
    (void)ar;
    luaL_error(L, "instruction limit");
}
static int number(lua_State *L, int arg, int lo, int hi) {
    lua_Integer v = luaL_checkinteger(L, arg);
    luaL_argcheck(L, v >= lo && v <= hi, arg, "out of range");
    return (int)v;
}
static struct cta_item *item(lua_State *L) {
    if (frame.count >= CTA_MAX) luaL_error(L, "too many items");
    struct cta_item *i = &frame.item[frame.count++];
    i->x = number(L, 1, 0, 239);
    i->y = number(L, 2, 0, 239);
    return i;
}
static int rect(lua_State *L) {
    struct cta_item *i = item(L);
    i->w = number(L, 3, 1, 240);
    i->h = number(L, 4, 1, 240);
    i->rgb = number(L, 5, 0, 0xffffff);
    return 0;
}
static int label(lua_State *L) {
    struct cta_item *i = item(L);
    i->text = 1;
    i->font = number(L, 3, 0, 4);
    i->rgb = number(L, 4, 0, 0xffffff);
    snprintf(i->str, sizeof i->str, "%s", luaL_checkstring(L, 5));
    i->centered = lua_toboolean(L, 6);
    return 0;
}
static int screen(lua_State *L) {
    frame.bg = number(L, 1, 0, 0xffffff);
    snprintf(frame.left, sizeof frame.left, "%s", luaL_optstring(L,2,""));
    snprintf(frame.ok, sizeof frame.ok, "%s", luaL_optstring(L,3,""));
    return 0;
}
static void setup(lua_State *L) {
    static const luaL_Reg libs[] = {
        {"_G",luaopen_base},{"math",luaopen_math},{"string",luaopen_string},
        {"table",luaopen_table},{"utf8",luaopen_utf8},{NULL,NULL}
    };
    for (int i=0; libs[i].name; i++) {
        luaL_requiref(L, libs[i].name, libs[i].func, 1);
        lua_pop(L,1);
    }
    const char *deny[] = {"dofile","loadfile","load","collectgarbage","print","warn",
                          "pcall","xpcall","setmetatable","getmetatable",NULL};
    for (int i=0; deny[i]; i++) {
        lua_pushnil(L);
        lua_setglobal(L,deny[i]);
    }
    lua_register(L,"screen",screen);
    lua_register(L,"rect",rect);
    lua_register(L,"label",label);
}
int main(void) {
    struct stat st;
    struct rlimit mem = {16<<20,16<<20};
    signal(SIGALRM, SIG_DFL);
    signal(SIGPIPE, SIG_IGN);
    sigset_t empty;
    sigemptyset(&empty);
    sigprocmask(SIG_SETMASK,&empty,NULL);
    alarm(2);
    if (fstat(3,&st) || !S_ISREG(st.st_mode) || st.st_size < 10 || st.st_size > CTA_SIZE ||
        setrlimit(RLIMIT_AS,&mem) || prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0)) return 1;
    if (!geteuid() && (chroot("/run/ct07-app-empty") || chdir("/") ||
                       setgroups(0,NULL) || setgid(11011) || setuid(11011))) return 1;
    if (pread(3,source,st.st_size,0) != st.st_size || memchr(source,0,st.st_size)) return 2;
    close(3);
    char *body = strchr(source,'\n');
    if (!body || memcmp(source,"CTAPP/1 ",8) || body-source > 71) return 2;
    *body++ = 0;
    source[strcspn(source,"\r")] = 0;
    if (!source[8]) return 2;
    lua_State *L = luaL_newstate();
    if (!L) return 3;
    setup(L);
    lua_sethook(L,budget,LUA_MASKCOUNT,150000);
    if (luaL_loadbufferx(L,body,strlen(body),"ctapp","t") || lua_pcall(L,0,0,0)) return 3;
    char key[2] = {0};
    do {
        alarm(1);
        memset(&frame,0,sizeof frame);
        strcpy(frame.title,source+8);
        lua_sethook(L,budget,LUA_MASKCOUNT,150000);
        lua_getglobal(L,"frame");
        lua_pushstring(L,key);
        if (lua_pcall(L,1,0,0)) return 4;
        if (send(0,&frame,sizeof frame,MSG_NOSIGNAL) != sizeof frame) return 5;
        alarm(0);
    } while (recv(0,key,1,0)==1);
    return 0;
}
