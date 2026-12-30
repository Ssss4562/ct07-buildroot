// Fixed, HTTPS-only notPipe transport. No credentials, cookies or arbitrary file access.
#include <curl/curl.h>
#include <arpa/inet.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <poll.h>
#include <signal.h>
static const char *servers[] = {
#include "hosts.inc"
    NULL};
static int allowed(const char *url, int media) {
    for (int i = 0; servers[i]; i++) {
        size_t n = strlen(servers[i]);
        if (strncmp(url, servers[i], n))
            continue;
        const char *path = url + n;
        if (strpbrk(path, "\r\n\\\t "))
            return 0;
        if (media) {
            if (!strncmp(path, "/companion/", 11))
                path += 10;
            return !strncmp(path, "/videoplayback?", 15) || !strncmp(path, "/latest_version?", 16);
        }
        return !strncmp(path, "/api/search?", 12) || !strncmp(path, "/api/v1/search?", 15) ||
               !strncmp(path, "/api/v1/videos/", 15);
    }
    return 0;
}
static int sendall(int fd, const void *ptr, size_t n) {
    const unsigned char *p = ptr;
    while (n) {
        ssize_t s = write(fd, p, n);
        if (s < 0 && errno == EINTR)
            continue;
        if (s <= 0)
            return -1;
        p += s;
        n -= s;
    }
    return 0;
}
static int number(int v) {
    uint32_t t = htonl(v);
    return sendall(1, &t, sizeof t);
}
#include <stdatomic.h>
enum { CHUNK = 14336, JOBS = 3, VIDEO_LIMIT = 32 * 1024 * 1024 };
// Only publish complete writes. Range workers can finish in any order.
struct stream {
    atomic_int block[VIDEO_LIMIT / CHUNK + 1];
    atomic_int contiguous, size, done;
    const char *url;
    int result, pos, frames, progress;
    int64_t origin;
};
struct transfer {
    unsigned char *buf;
    size_t count, max;
    int file;
    _Atomic int cancel;
    struct stream *stream;
    CURL *request;
};
static size_t receive(char *ptr, size_t size, size_t n, void *arg) {
    struct transfer *t = arg;
    size_t k = size * n;
    if (t->stream) {
        long status = 0;
        curl_easy_getinfo(t->request, CURLINFO_RESPONSE_CODE, &status);
        if (status != 200) return k; // Discard redirect/error bodies.
    }
    if (k > t->max - t->count) {
        t->cancel = 2;
        return 0;
    }
    if (t->file >= 0) {
        if (sendall(t->file, ptr, k))
            return 0;
    } else
        memcpy(t->buf + t->count, ptr, k);
    t->count += k;
    if (t->stream)
        t->stream->contiguous = (int)t->count;
    return k;
}
static int progress(void *opaque, curl_off_t total, curl_off_t now, curl_off_t up,
                    curl_off_t sent) {
    (void)total;
    (void)now;
    (void)up;
    (void)sent;
    struct transfer *t = opaque;
    if (t->stream) return t->cancel != 0; // Only the decoder consumes controls.
    char c;
    if (recv(0, &c, 1, MSG_DONTWAIT | MSG_PEEK) == 1 && c == '!') {
        recv(0, &c, 1, MSG_DONTWAIT);
        t->cancel = 1;
        return 1;
    }
    return 0;
}
#include "ranges.h"
static int request_url(const char *url, struct transfer *t, int redirects) {
    int media = t->file >= 0;
    if (!allowed(url, media))
        return -1;
    if (media && strstr(url, "/videoplayback?"))
        return ranged(url, t);
    CURL *curl = curl_easy_init();
    if (!curl)
        return -1;
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "https");
    curl_easy_setopt(curl, CURLOPT_PROXY, "");
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "notPipe CT07/1.0");
    curl_easy_setopt(curl, CURLOPT_CAINFO, "/etc/ssl/certs/ca-certificates.crt");
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, media ? 90L : 13L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 100L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 10L);
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, receive);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, t);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, progress);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, t);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_MAXFILESIZE_LARGE, (curl_off_t)t->max);
    t->request = curl;
    CURLcode code = curl_easy_perform(curl);
    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    if (!code && status >= 300 && status < 400 && media && redirects > 0) {
        char *next = NULL;
        curl_easy_getinfo(curl, CURLINFO_REDIRECT_URL, &next);
        if (next && allowed(next, 1) && !ftruncate(t->file, 0) &&
            lseek(t->file, 0, SEEK_SET) >= 0) {
            t->count = 0;
            int rc = request_url(next, t, redirects - 1);
            curl_easy_cleanup(curl);
            return rc;
        }
    }
    curl_easy_cleanup(curl);
    if (t->cancel == 1)
        return -3;
    if (t->cancel == 2 || code == CURLE_FILESIZE_EXCEEDED)
        return -2;
    if (code || status != 200 || !t->count) {
        fprintf(stderr, "notPipe network %d http %ld\n", code, status);
        return -1;
    }
    return 0;
}
static int get(const char *url, struct transfer *t) { return request_url(url, t, 4); }
#ifdef NET_CHECK
int main(int argc, char **argv) {
    static unsigned char buf[2 * 1024 * 1024];
    struct transfer t = {.buf = buf, .max = sizeof buf, .file = -1};
    if (argc != 2 || get(argv[1], &t))
        return 1;
    return sendall(1, buf, t.count);
}
#endif
