#include <dirent.h>
#include <grp.h>
#include <sys/statvfs.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <ctype.h>
static int64_t boot_time;
static int sleeping, booting;
static int live_md(void) {
    if (!real)
        return -1;
    unsigned state = 0;
    int fd = open("/dev/ccci_ioctl0", O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0)
        return -1;
    int rc = ioctl(fd, _IOR('C', 1, unsigned), &state);
    close(fd);
    return rc ? -1 : (int)state;
}
static void reboot_phone(int shutdown) {
    if (!real)
        return;
    if (usb_worker || system("/etc/usb-mode stop")) {
        info(tr("USB занят"));
        return;
    }
    keypad_dark();
    sync();
    if (!access("/run/card-ready", F_OK))
        system("umount /run/card");
    if (!access("/run/internal-ready", F_OK))
        system("umount /run/internal");
    system("umount /run/midlet; umount /opt/jvm; umount /run/phone; umount /userdata || mount -o "
           "remount,ro /userdata");
    if (!access("/run/system-ready", F_OK))
        system("mount -o remount,ro /ct07-system");
    sync();
    if (reboot(shutdown ? RB_POWER_OFF : RB_AUTOBOOT))
        info(tr("Ошибка питания"));
}
static int fd_app = -1,java_paused;
static unsigned char paused_frame[H * W * 3];
static pid_t worker = 0, jpid = 0;
static unsigned char rgb[H * W * 3], pending[H * W * 3];
#define ART_LAUNCH "/ct07-system/ct07-art/launch"
static int have_frame, got, android_app, mre_app;
static int64_t app_start, java_exit_deadline;
static void picture(void) {
    const unsigned char *p = rgb;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++, p += 3)
            fb[y][x] = (p[0] << 16) | (p[1] << 8) | p[2];
}
#include "java-audio.h"
static void request_java_exit(void) {
    if (java_exit_deadline || fd_app < 0) return;
    // EOF on the keypad side requests pauseApp/destroyApp. Continue receiving
    // display data so an exit callback cannot block on a full screen socket.
    shutdown(fd_app, SHUT_WR);
    java_exit_deadline = tick + 3000;
    js_interrupt();
}
static void endjava(void) {
    java_exit_deadline = 0;java_paused=0;
    js_close();
    if (jpid > 0) {
        kill(jpid, SIGKILL);
        waitpid(jpid, NULL, 0);
        jpid = 0;
    }
    if (fd_app >= 0)
        close(fd_app);
    fd_app = -1;
    have_frame = got = 0;
    if (!android_app && !mre_app)
        unlink("/run/ct07.jar");
    android_app = mre_app = 0;
}
static void java_key(int k, int up) {
    if (fd_app < 0 || java_exit_deadline)
        return;
    unsigned char data = k | (up ? 128 : 0);
    send(fd_app, &data, 1, MSG_DONTWAIT | MSG_NOSIGNAL);
}
#include "keymouse.h"
#define MRE_LAUNCH "/ct07-system/ct07-mre/ct07-mre"
static void launch_app(int android, int vxp, int online) {
    if(java_paused){info(tr("Закройте игру в Открытых"));return;}
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair)) {
        info(tr("Нет памяти"));
        return;
    }
    int sound[2] = {-1, -1};
    if (!android && vxp < 0 && !pipe2(sound, O_CLOEXEC)) {
        if (fcntl(sound[0], F_SETFL, O_NONBLOCK) || fchown(sound[1], 11001, 11001)) {
            close(sound[0]);
            close(sound[1]);
            sound[0] = sound[1] = -1;
        }
    }
    pid_t p = fork();
    if (!p) {
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        close(pair[0]);
        dup2(pair[1], 0);
        dup2(pair[1], 1);
        close(pair[1]);
        if (vxp >= 0) {
            if (dup2(vxp, 3) < 0 || fcntl(3, F_SETFD, 0)) _exit(53);
            for (int i = 4; i < 4096; i++) close(i);
            execl(MRE_LAUNCH, "ct07-mre", (char *)0);
            _exit(53);
        }
        if (android) {
            int nullfd = open("/dev/null", O_WRONLY);
            if (nullfd < 0 || dup2(nullfd, 2) < 0) _exit(125);
            execl(android == 2 ? PIPE_ENTRY : ART_LAUNCH,
                  "launch", (char *)0);
            _exit(127);
        }
        if (access("/opt/jvm/me.jar", R_OK)) {
            int rc = system("/etc/jvm-live </dev/null >/run/jvm-live.log 2>&1");
            if (rc) _exit(WIFEXITED(rc) ? WEXITSTATUS(rc) : 125);
        }
        if (sound[1] >= 0 && (dup2(sound[1], 3) < 0 || fcntl(3, F_SETFD, 0))) _exit(125);
        for (int i = sound[1] >= 0 ? 4 : 3; i < 4096; i++) close(i);
        if (setgroups(0, NULL) || setgid(online ? 3003 : 11001) || setuid(11001) || chdir("/run/midlet"))
            _exit(125);
        setenv("HOME", "/run/midlet", 1);
        execl("/opt/jvm/jre/bin/java", "java", "-Xms8m", "-Xmx48m", "-Djava.awt.headless=true",
              online ? "-Dct07.online=true" : "-Dct07.online=false",
              sound[1] >= 0 ? "-Dct07.audio=true" : "-Dct07.audio=false",
              "-Duser.home=/run/midlet", "-cp", "/opt/jvm/me.jar", "CT07", "/run/ct07.jar",
              (char *)0);
        _exit(127);
    }
    close(pair[1]);
    if (sound[1] >= 0) close(sound[1]);
    js_pipe = sound[0];
    if (p < 0) {
        js_close();
        close(pair[0]);
        info(tr("Нет памяти"));
        return;
    }
    fd_app = pair[0];
    jpid = p;
    have_frame = got = 0;
    mouse_reset();
    android_app = android;
    mre_app = vxp >= 0;
    app_start = tick;
    go(JAVA);
}
static void launch_vm(int android) {
    launch_app(android, -1, 0);
}
static void midlet(int fd, int online) {
    if(java_paused){info(tr("Удерживайте зелёную трубку для возврата в игру"));return;}
    int out = open("/run/ct07.jar", O_CREAT | O_TRUNC | O_NOFOLLOW | O_WRONLY, 0600);
    if (out < 0)
        return;
    char buf[8192];
    ssize_t n;
    while ((n = read(fd, buf, sizeof buf)) > 0)
        if (write(out, buf, n) != n)
            break;
    fchmod(out, 0644);
    close(out);
    if (n)
        info(tr("Ошибка чтения JAR"));
    else
        launch_app(0, -1, online);
}
static char rows[1500][160], urls[192][1024], history[10][1024];
static int links[1500], nr, nu, hist;
static void lines(const char *s, int id) {
    while (*s && nr < 1500) {
        const char *b = s, *p = s, *space = NULL;
        int w = 0;
        while (*p && p - b < 150) {
            const char *q = p;
            w += glyph(1, &q)->advance;
            if (w > 222) {
                if (space && space > b)
                    p = space;
                break;
            }
            if (*p == 32)
                space = p;
            p = q;
        }
        if (p == b)
            break;
        memcpy(rows[nr], b, p - b);
        rows[nr][p - b] = 0;
        links[nr++] = id;
        s += (p - b);
        while (*s == ' ')
            s++;
    }
}
#include "browser.h"
static void reader(void) {
    if(hist){web_reader();return;}
    header(reader_sms ? tr("Сообщение") : ussd_read ? tr("Ответ USSD") : tr("Документ"), 0);
    box(2, 51, 236, 237, 0xf5fcff, 248);

    int start = sel < 10 ? 0 : sel - 9;
    for (int i = start; i < nr && i < start + 11; i++) {
        int y = 69 + (i - start) * 21;
        if (i == sel)
            box(3, y - 17, 231, 21, 0x1261aa, 255);
        text(6, y, 1, i == sel ? WHITE : links[i] >= 0 ? 0x0d58bc : INK, rows[i]);
        if (links[i] >= 0)
            box(6, y + 2, width(1, rows[i]), 1, i == sel ? WHITE : 0x0d58bc, 200);
    }
    soft(hist         ? tr("Адрес")
         : reader_sms ? tr("Ещё")
                      : "",
         nr && links[sel] >= 0 ? tr("Открыть") : "", tr("Назад"));
}
static char path[768], files[128][256];
static int folder[128], nf, rootlen, kind;
static unsigned char file_mark[128];
static int marked_count;
static struct stat folder_stat, file_stat[128];
static int file_selected(int i) {
    return !folder[i] && (marked_count ? file_mark[i] : i == sel);
}
static int visible_name(const char *s) {
    return *s && *s != '.' && strcasecmp(s, "data") && strcasecmp(s, "JavaData") &&
           !strpbrk(s, "/\r\n") && strlen(s) <= 254;
}
static int ends(const char *name, const char *ext) {
    size_t n = strlen(name), m = strlen(ext);
    return n >= m && !strcasecmp(name + n - m, ext);
}
static int video_file(const char *s) {
    return ends(s, ".avi") || ends(s, ".mp4") || ends(s, ".3gp") || ends(s, ".m4v") ||
           ends(s, ".mov") || ends(s, ".mkv") || ends(s, ".webm") || ends(s, ".mpg") ||
           ends(s, ".mpeg") || ends(s, ".ts");
}
static int music_file(const char *s) {
    return ends(s, ".mp3") || ends(s, ".wav") || ends(s, ".flac") || ends(s, ".ogg") ||
           ends(s, ".opus") || ends(s, ".m4a") || ends(s, ".aac") || ends(s, ".amr") ||
           ends(s, ".mid") || ends(s, ".midi");
}
// Match the current folder's visible sort order, without crossing into other media.
static int adjacent_media(int from, int direction, int wrap) {
    if (from < 0 || from >= nf || folder[from] || (!wrap && kind == 6)) return -1;
    int video = video_file(files[from]);
    if (!video && !music_file(files[from])) return -1;
    int i = from;
    for (int n = 1; n < nf; n++) {
        i += direction;
        if (!wrap && (i < 0 || i >= nf)) break;
        i = (i + nf) % nf;
        if (!folder[i] && (video ? video_file(files[i]) : music_file(files[i]))) return i;
    }
    return -1;
}
static int photo(const char *s) {
    return ends(s, ".webp") || ends(s, ".jpg") || ends(s, ".jpeg") || ends(s, ".png") || ends(s, ".bmp") || ends(s, ".gif");
}
static const char *files_root(void) {
    if ((kind==15 || kind==16)) return shot_path();
    if (kind == 11) return "/run/phone/Apps";
    if (kind == 9) return web_downloads();
    if (kind == 8)
        return !access("/run/internal-ready", F_OK) ? "/run/internal/Videos" :
               !access("/run/card-ready", F_OK) ? "/run/card/Videos" : "/run/phone/Videos";
    if (kind == 7 && !access("/run/internal-ready", F_OK))
        return "/run/internal/MRE";
    if (kind==6) {
        const char *recordings=recordings_path();
        return recordings ? recordings : "/run/internal/Recordings";
    }
    if (kind == 1)
        return "/run/phone/Pictures";
    if (kind == 2)
        return "/run/phone/Java";
    if (kind == 3 || kind == 10)
        return "/run/phone/Music";
    return "/run/phone";
}
static void clear_file_marks(void) {
    memset(file_mark,0,sizeof file_mark);
    marked_count=0;
}
static void toggle_file_mark(void) {
    if (sel>=0 && sel<nf && !folder[sel]) {
        file_mark[sel]^=1;
        marked_count+=file_mark[sel] ? 1 : -1;
    }
}
static int bt_collect(void) {
    bt_files=0;
    for(int i=0;i<nf;i++) {
        if (!file_selected(i)) continue;
        if(strpbrk(files[i],"\r\n") || strpbrk(path,"\r\n") ||
           snprintf(bt_out[bt_files],sizeof bt_out[0],"%s/%s",path,files[i]) >= (int)sizeof bt_out[0]) {
            bt_files=0;
            return 0;
        }
        bt_files++;
    }
    return bt_files;
}
static void scan(void) {
    clear_file_marks();
    bt_files=0;
    nf = 0;
    sel = 0;
    if (kind!=6 && kind!=9 && kind!=15 && kind!=16 && !strcmp(path, files_root())) {
        if (!access("/run/internal-ready", F_OK)) {
            copy_text(files[nf], sizeof files[nf], tr("E: Накопитель"));
            folder[nf++] = 3;
        }
        if (!access("/run/card-ready", F_OK)) {
            copy_text(files[nf], sizeof files[nf], tr("F: Карта памяти"));
            folder[nf++] = 2;
        }
    }
    int first = nf;
    DIR *dir = opendir(path);
    if (!dir)
        return;
    struct dirent *e;
    if (fstat(dirfd(dir), &folder_stat)) {
        closedir(dir);
        return;
    }
    while ((kind==15 || kind==16 || nf < 128) && (e = readdir(dir))) {
        const char *s = e->d_name;
        if (!visible_name(s))
            continue;
        struct stat st;
        if (fstatat(dirfd(dir), s, &st, AT_SYMLINK_NOFOLLOW))
            continue;
        if ((kind==15 || kind==16) && (!S_ISREG(st.st_mode) || !ends(s,".png"))) continue;
        if (kind==6 && (!S_ISREG(st.st_mode) || !ends(s,".wav"))) continue;
        if (!S_ISDIR(st.st_mode) &&
            (!S_ISREG(st.st_mode) || ((kind == 1 || kind == 14) && !photo(s)) || (kind == 2 && !ends(s, ".jar")) ||
             ((kind == 3 || kind == 10) && !music_file(s)) || (kind == 8 && !video_file(s)) ||
             (kind == 17 && !ends(s,".jpg") && !ends(s,".jpeg") && !ends(s,".png")) ||
             (kind == 5 && !ends(s, ".nth")) ||
             (kind == 13 && !ends(s,".jar") && !ends(s,".ctapp")) ||
             (kind == 11 && !ends(s, ".ctapp")) ||
             (kind == 7 && !ends(s, ".vxp")) ||
             (kind == 4 && !ends(s, ".mp3"))))
            continue;
        if(nf==128){
            if(strcasecmp(s,files[127])<=0)continue;
            nf--;
        }
        int i = nf++;
        while (i > first && ((kind==6 || kind==15 || kind==16) ? strcasecmp(s,files[i-1])>0 :
                                           strcasecmp(s,files[i-1])<0)) {
            memcpy(files[i], files[i - 1], 256);
            folder[i] = folder[i - 1];
            file_stat[i] = file_stat[i - 1];
            i--;
        }
        copy_text(files[i], sizeof files[i], s);
        folder[i] = S_ISDIR(st.st_mode);
        file_stat[i] = st;
    }
    closedir(dir);
}
static void browse(int type) {
    if (!real) {
        info(tr("На устройстве"));
        return;
    }
    kind = type;
    copy_text(path, sizeof path, files_root());
    rootlen = strlen(path);
    go(FILES);
    scan();
}
static void drawfiles(void) {
    char selected[64];
    snprintf(selected,sizeof selected,tr("Выбрано: %d"),marked_count);
    header(marked_count ? selected : !strcmp(path, "/run/card") ? tr("F: Карта памяти")
           : !strcmp(path, "/run/internal") ? tr("E: Накопитель")
           : !kind && !strcmp(path, "/run/phone") && !access("/run/system-ready", F_OK) ? tr("C: Телефон")
           : kind == 1                ? tr("Изображения")
           : kind == 2                ? "Java ME"
           : (kind==15 || kind==16)               ? tr("Снимки экрана")
           : kind == 17               ? tr("Фото JPG или PNG")
           : kind == 14               ? tr("Фото или GIF")
           : kind == 13               ? tr("Установка")
           : kind == 11               ? "CT Apps"
           : kind == 10               ? "Winamp"
           : kind == 3                ? tr("Музыка")
           : kind == 4                ? tr("Выбрать MP3")
           : kind == 5                ? tr("Темы Nokia")
           : kind == 6                ? tr("Записи диктофона")
           : kind == 7                ? "MRE"
           : kind == 8                ? tr("Видео")
           : kind == 9                ? tr("Загрузки")
                                      : tr("Файлы"),
           nf ? sel + 1 : 0);
    if (!nf)
        center(120, 138, 2, WHITE, tr("Папка пуста"));
    int top = sel < 6 ? 0 : sel - 5;
    for (int i = top; i < nf && i < top + 6; i++) {
        int y = 52 + (i - top) * 39;
        if (sel == i)
            selection(1, y, 237, 38, 0);
        icon(folder[i]                ? 11
             : photo(files[i])        ? 4
             : video_file(files[i])    ? 5
             : music_file(files[i])    ? 4
             : ends(files[i], ".vxp") ? 14
             : ends(files[i], ".ctapp") ? 7
             : ends(files[i], ".jar") ? 7
                                      : 13,
             20, y + 18, 28);
        if (file_mark[i]) sprite(status_mark,26,y+24,17);
        text(39, y + 25, width(1, files[i]) < 194 ? 1 : 0, i == sel ? INK : WHITE, files[i]);
    }
    soft(tr("Обнов."), kind==13 && nf && !folder[sel] ? tr("Устан.") : kind==14 && nf && !folder[sel] ? tr("Выбрать") : marked_count && nf && !folder[sel] ? tr("Метка") : tr("Открыть"), tr("Назад"));
}
static void import_nth(int fd) {
    char tmp[]="/run/phone/.nth.XXXXXX";
    int out=mkstemp(tmp);
    if (out<0) { info(tr("Нет места для темы")); return; }
    pid_t pid=fork();
    if (!pid) {
        if (dup2(fd,0)<0 || dup2(out,1)<0) _exit(1);
        for (int n=3;n<256;n++) close(n);
        execl("/usr/bin/picture","picture","--nth",(char *)0);
        _exit(1);
    }
    int status;
    struct stat st;
    int ok=pid>0 && waitpid(pid,&status,0)==pid && !status && !fstat(out,&st) &&
           nth_cache_valid(out,st.st_size) && !fsync(out);
    close(out);
    if (!ok || rename(tmp,NTH_FILE)) {
        unlink(tmp);
        info(tr("Тема не поддерживается"));
        return;
    }
    theme=4;
    grid=1;
    background=-1;
    wallpaper();
    save();
    info(tr("Тема применена"));
}
static int is_webp(int fd) {
    unsigned char h[12];
    return pread(fd,h,sizeof h,0)==sizeof h && !memcmp(h,"RIFF",4) && !memcmp(h+8,"WEBP",4);
}
static int pick_target;
static void pick_paper(int target){
    pick_target=target;
    browse(14);
}
static void open_picture(int fd){
    char sig[6];
    if(pread(fd,sig,6,0)==6 && (!memcmp(sig,"GIF87a",6)||!memcmp(sig,"GIF89a",6))){
        if(gif_open(fd,rgb))go(IMAGE);
        else info(tr("Ошибка изображения"));
        return;
    }
    pid_t p = fork();
    if (!p) {
        dup2(fd, 0);
        int out = open("/run/still", O_WRONLY | O_TRUNC | O_CREAT, 0600);
        if (out < 0)
            _exit(1);
        dup2(out, 1);
        close(out);
        execl("/usr/bin/picture", "picture", (char *)0);
        _exit(1);
    }
    int status;
    if (p > 0 && waitpid(p, &status, 0) > 0 && !status) {
        FILE *pic = fopen("/run/still", "rb");
        if (pic && fread(rgb, sizeof rgb, 1, pic))
            go(IMAGE);
        else
            info(tr("Ошибка чтения"));
        if (pic)
            fclose(pic);
    } else
        info(tr("Ошибка изображения"));
}
static void open_selected(int online);
static void openfile(void) { open_selected(0); }
static void open_selected(int online) {
    if (!nf || !real)
        return;
    char name[1100];
    snprintf(name, sizeof name, "%s/%s", path, files[sel]);
    if (folder[sel] >= 2) {
        copy_text(path, sizeof path, folder[sel] == 3 ? "/run/internal" : "/run/card");
        rootlen = strlen(path);
        scan();
        return;
    }
    if (folder[sel]) {
        if (strlen(name) >= sizeof path)
            return;
        struct stat st;
        if (lstat(name, &st) || !S_ISDIR(st.st_mode))
            return;
        if (!copy_text(path, sizeof path, name)) return;
        scan();
        return;
    }
    int media = kind != 4 && (video_file(name) || music_file(name));
    int fd = open(name, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    struct stat st;
    if (fd < 0 || fstat(fd, &st) || !S_ISREG(st.st_mode) || (!media && st.st_size > (16 << 20))) {
        if (fd >= 0)
            close(fd);
        info(tr("Файл недоступен\nили больше 16 МБ"));
        return;
    }
    if (ends(name,".ctapp")) {
        if (st.st_size > CTA_SIZE) info(tr("CT App больше 64 КБ"));
        else cta_open(fd);
    } else if (ends(name,".nth")) import_nth(fd);
    else if (kind == 4 && ends(name, ".mp3")) {
        if (copy_text(selected_ring, sizeof selected_ring, name)) go(PICK_RING);
        else info(tr("Слишком длинный путь"));
    } else if (media)
        play_file(fd, files[sel], ends(name, ".mp3"), video_file(name), ends(name, ".wav"), kind == 10);
    else if (photo(name) || is_webp(fd)) {
        open_picture(fd);
    } else if (ends(name, ".vxp")) {
        if (access(MRE_LAUNCH, X_OK))
            info(tr("MRE не установлен"));
        else
            launch_app(0, fd, 0);
    } else if (ends(name, ".jar"))
        midlet(fd, online);
    else if (ends(name, ".txt") || ends(name, ".log") || ends(name, ".md")) {
        hist = 0;
        go(READER);
        readpage(fdopen(fd, "r"), 0);
        return;
    } else {
        char b[80];
        snprintf(b, sizeof b, tr("Размер %lld байт"), (long long)st.st_size);
        info(b);
    }
    close(fd);
}
static void address(void) {
    web_search = 0;
    edit(4);
    mode = 2;
}
#include "browser-keys.h"
static void visuals(void) {
    if (booting)
        draw_style(BOOT_PAPER,saver_style[BOOT_PAPER],tick-boot_time);
    else if (sleeping==1)
        draw_style(SLEEP_PAPER,saver_style[SLEEP_PAPER],tick-last_input-screen_time*1000);
}
