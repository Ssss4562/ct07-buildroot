#pragma once
#define CHROME_DIR "/ct07-system/ct07-online"
static int chrome_fd=-1, chrome_ready, chrome_x, chrome_y, chrome_slow, chrome_text;
static int chrome_consent, chrome_zoom;
static const char *chrome_scale[]={"100%","120%","150%","80%"};
static pid_t chrome_pid;
enum {WEB_BROWSER, WEB_4PDA, WEB_MAX, WEB_TG};
static int chrome_app, chrome_first, chrome_focus, chrome_timeout;
static const char *const chrome_app_name[]={"Chromium","4PDA","MAX","Telegram"};
static const char *const web_url[]={"","https://4pda.to/forum/index.php","https://web.max.ru/","https://web.telegram.org/k/"};
static const char *const web_alt[]={"","https://4pda.to/","","https://web.telegram.org/a/"};
static char chrome_url[1024];
static struct {
    uint16_t pix[240][240];
    char url[1024];
} chrome_frame;
static void chrome_close(void) {
    if (chrome_fd>=0) close(chrome_fd);
    if (chrome_pid>0) kill(chrome_pid,SIGTERM);
    chrome_pid=chrome_ready=chrome_app=chrome_focus=chrome_timeout=0;
    chrome_fd=-1;
    explicit_bzero(&chrome_frame,sizeof chrome_frame);
    explicit_bzero(chrome_url,sizeof chrome_url);
}
static void chrome_send(char op,const char *s) {
    char buf[1025];
    size_t n=s?strlen(s):0;
    if (chrome_fd<0 || n>=sizeof buf) return;
    buf[0]=op;
    if(n)memcpy(buf+1,s,n);
    send(chrome_fd,buf,n+1,MSG_DONTWAIT|MSG_NOSIGNAL);
}
static void chrome_screen(void);
static void chrome_open(const char *);
static void chrome_key(char);
static void chrome_update(void);
