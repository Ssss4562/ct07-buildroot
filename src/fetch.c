#include <ctype.h>
#include <curl/curl.h>
#include <grp.h>
#include "html-page.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>

static char payload[2 * 1024 * 1024 + 1];
static size_t used;
static int download;
static size_t limit = sizeof payload - 1;
static size_t receive(char *ptr, size_t size, size_t n, void *data) {
    (void)data;
    size_t count = size * n;
    if (count > limit - used)
        return 0;
    if (download) {
        if (fwrite(ptr, 1, count, stdout) != count)
            return 0;
    } else
        memcpy(payload + used, ptr, count);
    used += count;
    return count;
}
int main(int argc, char **argv) {
    download = argc == 3 && !strcmp(argv[2], "--download");
    int image = argc == 3 && !strcmp(argv[2], "--image");
    if (download)
        limit = 64UL << 20;
    if ((argc != 2 && !image && !download) || !web(argv[1]))
        return 1;
    struct rlimit mem = {80 << 20, 80 << 20};
    if (setrlimit(RLIMIT_AS, &mem) < 0)
        return 1;
    if (!getuid() && (setgroups(0, NULL) || setgid(3003) || setuid(65534)))
        return 1;
    alarm(download ? 185 : 25);
    CURL *c = curl_easy_init();
    if (!c)
        return 1;
    curl_easy_setopt(c, CURLOPT_URL, argv[1]);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, receive);
    curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, download ? 180L : image ? 10L : 20L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 8L);
    curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(c, CURLOPT_CAINFO, "/etc/ssl/certs/ca-certificates.crt");
    curl_easy_setopt(c, CURLOPT_USERAGENT, "Mozilla/5.0 (Linux; Mobile) CT07/4.0");
    CURLcode code = curl_easy_perform(c);
    if (code) {
        if (!download && !image)
            printf("Ошибка сети %d\n%s\n", code, curl_easy_strerror(code));
        curl_easy_cleanup(c);
        return 2;
    }
    char *url = NULL;
    curl_easy_getinfo(c, CURLINFO_EFFECTIVE_URL, &url);
    char *type = NULL;
    curl_easy_getinfo(c, CURLINFO_CONTENT_TYPE, &type);
    if (download || image) {
        if (image && fwrite(payload, 1, used, stdout) != used)
            return 1;
        curl_easy_cleanup(c);
        return !used || fflush(stdout) || ferror(stdout);
    }
    if (type && !strncasecmp(type, "image/", 6)) {
        printf("Изображение\t%s\t\n", url);
        curl_easy_cleanup(c);
        return 0;
    }
    if (type && strncasecmp(type, "text/", 5) && strncasecmp(type, "application/xhtml+xml", 21)) {
        printf("Файл для загрузки\t%s\nОткройте Функции → Скачать\n", url);
        curl_easy_cleanup(c);
        return 0;
    }
    int lines = html_page_write(stdout, payload, (int)used, url);
    curl_easy_cleanup(c);
    return lines ? 0 : 3;
}
