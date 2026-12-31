#pragma once
enum { WEB_IDLE, WEB_PAGE, WEB_IMAGE, WEB_DECODE, WEB_FILE };
enum { WEB_ROWS = 11, WEB_MAX_IMAGES = 32, WEB_THUMB = 224 * 105 * 3 };
static struct web_image {
    char src[1024];
    int row, ready;
    unsigned char rgb[WEB_THUMB];
} web_images[WEB_MAX_IMAGES];
static int web_job, web_count, web_current, web_top, web_x = 14, web_y = 10, web_mouse = 1;
static int web_positions[10], web_restore;
static char web_name[112];
static int web_dir = -1, web_large;
static unsigned char web_full[224 * 231 * 3];
static const char *web_downloads(void) {
    return !access("/run/internal-ready", F_OK) ? "/run/internal/Downloads"
           : !access("/run/card-ready", F_OK)   ? "/run/card/Downloads"
                                                : "/run/phone/Downloads";
}
static int web_image_at(int row) {
    for (int i = 0; i < web_count; i++)
        if (row >= web_images[i].row && row < web_images[i].row + (web_large ? WEB_ROWS : 5))
            return i;
    return -1;
}
static void readpage(FILE *f, int html) {
    nr = nu = web_count = web_top = sel = web_large = 0;
    char b[4096];
    while (f && nr < 1499 && fgets(b, sizeof b, f)) {
        b[strcspn(b, "\r\n")] = 0;
        char *u = html ? strchr(b, '\t') : NULL;
        int id = -1;
        if (u) {
            *u++ = 0;
            char *target = strchr(u, '\t');
            if (target) {
                *target++ = 0;
                if (web_count >= WEB_MAX_IMAGES || nr > 1495)
                    continue;
                struct web_image *im = &web_images[web_count];
                if (!copy_text(im->src, sizeof im->src, u)) continue;
                web_count++;
                im->ready = 0;
                im->row = nr;
                if (*target)
                    u = target;
            }
            if (nu < 192 && *u && copy_text(urls[nu], sizeof urls[nu], u))
                id = nu++;
            if (target) {
                for (int j = 0; j < 5; j++) {
                    snprintf(rows[nr], sizeof rows[0], "%.145s", j == 2 ? b : "");
                    links[nr++] = id;
                }
                continue;
            }
        }
        lines(b, id);
    }
    if (nr == 5 && web_count == 1 && links[0] >= 0 && !strcmp(web_images[0].src, urls[links[0]])) {
        web_large = 1;
        while (nr < WEB_ROWS) {
            rows[nr][0] = 0;
            links[nr++] = links[0];
        }
    }
    if (!nr)
        lines(tr("Пустая страница"), -1);
    if (f)
        fclose(f);
}
static void web_cleanup(int success) {
    if (web_dir >= 0) {
        if (!success)
            unlinkat(web_dir, web_name, 0);
        close(web_dir);
        web_dir = -1;
    }
    if (real) {
        unlink("/run/web.tmp");
        unlink("/run/web.img");
    }
    web_job = WEB_IDLE;
}
static void cancelweb(void) {
    if (worker > 0) {
        kill(worker, SIGKILL);
        while (waitpid(worker, NULL, 0) < 0 && errno == EINTR) {
        }
        worker = 0;
    }
    web_cleanup(0);
}
static int web_spawn(int job, const char *url, int fd) {
    if (fd < 0)
        return 0;
    worker = fork();
    if (!worker) {
        if (dup2(fd, STDOUT_FILENO) < 0)
            _exit(1);
        close(fd);
        if (job == WEB_DECODE) {
            int in = open("/run/web.img", O_RDONLY | O_NOFOLLOW);
            if (in < 0 || dup2(in, 0) < 0)
                _exit(1);
            close(in);
            execl("/usr/bin/picture", "picture", web_large ? "--large" : "--web", (char *)0);
        } else
            execl("/usr/bin/fetch", "fetch", url,
                  job == WEB_FILE    ? "--download"
                  : job == WEB_IMAGE ? "--image"
                                     : NULL,
                  (char *)0);
        _exit(127);
    }
    close(fd);
    if (worker < 0) {
        worker = 0;
        return 0;
    }
    web_job = job;
    return 1;
}
static int web_temp(const char *file) {
    return open(file, O_WRONLY | O_TRUNC | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
}
static void web_images_next(void) {
    if (!real || !hist || worker || page != READER)
        return;
    for (int i = 0; i < web_count; i++) {
        struct web_image *im = &web_images[i];
        if (!im->ready && im->row < web_top + WEB_ROWS && im->row + 5 > web_top) {
            web_current = i;
            if (web_spawn(WEB_IMAGE, im->src, web_temp("/run/web.img")))
                return;
            im->ready = -1;
        }
    }
}
static void web_scroll(int top) {
    int max = nr > WEB_ROWS ? nr - WEB_ROWS : 0;
    web_top = top < 0 ? 0 : top > max ? max : top;
    if (web_mouse)
        sel = web_top + web_y / 21;
    if (sel >= nr)
        sel = nr ? nr - 1 : 0;
}
static int web_hit(void) {
    int row = web_mouse ? web_top + web_y / 21 : sel;
    if (row < 0 || row >= nr ||
        (web_mouse && web_image_at(row) < 0 && web_x > width(1, rows[row]) + 10))
        return -1;
    return links[row];
}
static void web_done(int status) {
    int job = web_job;
    worker = 0;
    if (job == WEB_PAGE) {
        readpage(fopen("/run/web.tmp", "r"), 1);
        if (status && nr == 1)
            copy_text(rows[0], sizeof rows[0], tr("Не удалось загрузить"));
        sel = web_restore;
        web_scroll(web_restore);
    } else if (job == WEB_IMAGE || job == WEB_DECODE) {
        struct web_image *im = &web_images[web_current];
        if (!status && job == WEB_IMAGE && web_spawn(WEB_DECODE, NULL, web_temp("/run/web.tmp")))
            return;
        im->ready = -1;
        if (!status && job == WEB_DECODE) {
            FILE *f = fopen("/run/web.tmp", "rb");
            if (f && fread(web_large ? web_full : im->rgb,
                           web_large ? sizeof web_full : sizeof im->rgb, 1, f) == 1)
                im->ready = 1;
            if (f)
                fclose(f);
        }
    } else if (job == WEB_FILE && page == READER) {
        char message[200];
        snprintf(message, sizeof message, tr("Сохранено в Downloads\n%s"), web_name);
        info(status ? tr("Ошибка загрузки файла") : message);
    }
    web_cleanup(!status);
}
static void web_filename(char *out, size_t capacity, const char *url) {
    if (!capacity) return;
    const char *end = url + strcspn(url, "?#"), *base = end;
    while (base > url && base[-1] != '/')
        base--;
    size_t n = 0;
    while (base < end && n < 88 && n + 1 < capacity) {
        unsigned char c = *base++;
        out[n++] = (isalnum(c) || c == '.' || c == '-' || c == '_') ? c : '_';
    }
    out[n] = 0;
    if (!n || out[0] == '.')
        copy_text(out, capacity, "download.bin");
}
static void web_download(const char *url) {
    if (!real || !physical_key || web_job == WEB_FILE)
        return;
    cancelweb();
    const char *downloads = web_downloads();
    mkdir(downloads, 0700);
    web_dir = open(downloads, O_DIRECTORY | O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    char name[96];
    web_filename(name, sizeof name, url);
    for (int n = 0; web_dir >= 0 && n < 100; n++) {
        if (n)
            snprintf(web_name, sizeof web_name, "%d-%s", n, name);
        else
            copy_text(web_name, sizeof web_name, name);
        int fd =
            openat(web_dir, web_name, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
        if (fd < 0) {
            if (errno == EEXIST)
                continue;
            break;
        }
        if (web_spawn(WEB_FILE, url, fd))
            return;
        unlinkat(web_dir, web_name, 0);
        break;
    }
    if (web_dir >= 0)
        close(web_dir);
    web_dir = -1;
    info(tr("Не удалось создать файл"));
}
static void visit(const char *url, int remember) {
    if (!real)
        return;
    char target[1024];
    if (!strstr(url, "://") && (web_search || !strchr(url, '.') || strchr(url, ' '))) {
        size_t n = snprintf(target, sizeof target, "https://lite.duckduckgo.com/lite/?q=");
        for (const unsigned char *p = (const unsigned char *)url; *p && n + 4 < sizeof target; p++)
            n += snprintf(target + n, 4, "%%%02X", *p);
    } else
        snprintf(target, sizeof target, "%s%s", strstr(url, "://") ? "" : "https://", url);
    cancelweb();
    if (remember && !chrome_text && page!=READER && !access(CHROME_DIR "/chrome",X_OK)) {
        web_search=0;
        chrome_open(target);
        return;
    }
    if (remember) {
        if (hist)
            web_positions[hist - 1] = web_top;
        if (hist == 10) {
            memmove(history, history + 1, 9 * sizeof *history);
            memmove(web_positions, web_positions + 1, 9 * sizeof *web_positions);
            hist--;
        }
        web_positions[hist] = 0;
        if (copy_text(history[hist], sizeof history[hist], target)) hist++;
    }
    web_search = 0;
    web_restore = hist ? web_positions[hist - 1] : 0;
    if (page != READER)
        go(READER);
    sel = nr = nu = web_count = web_top = web_large = 0;
    web_x = 14;
    web_y = 10;
    if (!web_spawn(WEB_PAGE, target, web_temp("/run/web.tmp")))
        lines(tr("Не удалось открыть"), -1);
}
static void web_reader(void) {
    const char *url = history[hist - 1], *host = strstr(url, "://");
    host = host ? host + 3 : url;
    char title[27] = {0};
    size_t n = strcspn(host, "/?#");
    memcpy(title, host, n >= sizeof title ? sizeof title - 1 : n);
    header(NULL, 0);
    if (web_job == WEB_FILE) {
        struct stat st;
        long kb = !fstatat(web_dir, web_name, &st, AT_SYMLINK_NOFOLLOW) ? st.st_size / 1024 : 0;
        snprintf(title, sizeof title, tr("↓ %ld КБ"), kb);
    }
    text(6, 42, 1, WHITE, title);
    box(2, 51, 236, 237, 0xf5fcff, 255);
    if (web_job == WEB_PAGE)
        center(120, 156, 2, INK, tr("Загрузка…"));
    int hit = web_hit();
    for (int i = web_top; i < nr && i < web_top + WEB_ROWS; i++) {
        int y = 53 + (i - web_top) * 21;
        int idx = web_image_at(i);
        int active = web_mouse ? hit >= 0 && hit == links[i] : sel == i;
        if (active)
            box(3, y, 230, 21, 0x1261aa, 255);
        if (idx >= 0) {
            struct web_image *im = &web_images[idx];
            if (im->ready == 1) {
                unsigned char *p = (web_large ? web_full : im->rgb) + (i - im->row) * 21 * 224 * 3;
                for (int yy = y; yy < y + 21; yy++)
                    for (int x = 6; x < 230; x++, p += 3)
                        fb[yy][x] = p[0] << 16 | p[1] << 8 | p[2];
                continue;
            }
            if (i == im->row + 2 && !im->ready) {
                center(118, y + 16, 0, INK, tr("Загрузка рисунка…"));
                continue;
            }
        }
        text(6, y + 16, 1, active ? WHITE : links[i] >= 0 ? 0x0d58bc : INK, rows[i]);
        if (links[i] >= 0)
            box(6, y + 18, width(1, rows[i]), 1, active ? WHITE : 0x0d58bc, 200);
    }
    if (nr > WEB_ROWS) {
        int h = 231 * WEB_ROWS / nr;
        if (h < 9)
            h = 9;
        box(234, 53, 3, 231, 0xc0d7e8, 255);
        box(234, 53 + (231 - h) * web_top / (nr - WEB_ROWS), 3, h, 0x1261aa, 255);
    }
    if (web_mouse && nr) {
        struct keymouse saved = mouse;
        mouse =
            (struct keymouse){.visible = 1, .x = web_x + 6, .y = web_y + 53, .highlight = hit >= 0};
        mouse_draw();
        mouse = saved;
    }
    soft(tr("Функции"),
         web_large  ? tr("Скачать")
         : hit >= 0 ? tr("Открыть")
                    : "",
         web_job == WEB_FILE ? tr("Отмена") : tr("Назад"));
}
