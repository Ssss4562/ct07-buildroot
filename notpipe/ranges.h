// Some instances serve a short final range with an unknown total size.
// Accept only verified offsets, and never write pages past the first short one.
#include <pthread.h>
#include <stdatomic.h>

struct download {
    struct transfer *t;
    const char *url;
    atomic_int next, stop, end;
};
struct block {
    struct download *d;
    int offset, length, matched;
    unsigned char data[CHUNK];
};
static size_t block_write(char *p, size_t size, size_t n, void *opaque) {
    struct block *b = opaque;
    size_t bytes = size * n;
    if (bytes > sizeof b->data - b->length)
        return 0;
    memcpy(b->data + b->length, p, bytes);
    b->length += bytes;
    return bytes;
}
static size_t block_header(char *p, size_t size, size_t n, void *opaque) {
    struct block *b = opaque;
    size_t bytes = size * n;
    if (bytes > 20 && bytes < 128 && !strncasecmp(p, "Content-Range: bytes ", 21)) {
        char line[128];
        memcpy(line, p, bytes);
        line[bytes] = 0;
        long pos, last, size_hint;
        int fields = sscanf(line + 21, "%ld-%ld/%ld", &pos, &last, &size_hint);
        b->matched = fields >= 2 && pos == b->offset && last >= pos && last-pos < CHUNK;
        if (b->matched && fields == 3 && size_hint > last && size_hint <= VIDEO_LIMIT)
            b->d->t->stream->size = (int)size_hint;
    }
    return bytes;
}
static int block_progress(void *opaque, curl_off_t a, curl_off_t b, curl_off_t c, curl_off_t e) {
    struct block *part = opaque;
    struct download *d = part->d;
    if (d->stop || part->offset >= d->end)
        return 1;
    if (progress(d->t, a, b, c, e)) {
        d->stop = -3;
        return 1;
    }
    return 0;
}
static void *read_blocks(void *opaque) {
    struct download *d = opaque;
    struct block block = {.d = d};
    CURL *c = curl_easy_init();
    if (!c) {
        d->stop = -1;
        return NULL;
    }
    curl_easy_setopt(c, CURLOPT_URL, d->url);
    curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, "https");
    curl_easy_setopt(c, CURLOPT_PROXY, "");
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_FORBID_REUSE, 1L);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "notPipe CT07/1.0");
    curl_easy_setopt(c, CURLOPT_CAINFO, "/etc/ssl/certs/ca-certificates.crt");
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 5L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 10L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, block_write);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &block);
    curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, block_header);
    curl_easy_setopt(c, CURLOPT_HEADERDATA, &block);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, block_progress);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, &block);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    while (!d->stop) {
        int start = atomic_fetch_add(&d->next, CHUNK);
        if (start >= d->end)
            break;
        block.offset = start;
        char range[64];
        snprintf(range, sizeof range, "%d-%d", start, start + CHUNK - 1);
        curl_easy_setopt(c, CURLOPT_RANGE, range);
        int valid = 0;
        for (int attempt = 0; attempt < 2 && !d->stop; attempt++) {
            block.length = block.matched = 0;
            CURLcode rc = curl_easy_perform(c);
            long status = 0;
            curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
            if (start >= d->end)
                break;
            if (!rc && status == 206 && block.matched && block.length > 0) {
                valid = 1;
                break;
            }
            if ((status == 416 || status == 400) && start > 0) {
                valid = 1;
                block.length = 0;
                break;
            }
        }
        if (d->stop || start >= d->end)
            break;
        if (!valid) {
            d->stop = -1;
            break;
        }
        if (block.length < CHUNK) {
            int end = d->end, limit = start + block.length;
            while (end > limit && !atomic_compare_exchange_weak(&d->end, &end, limit)) {
            }
        }
        if ((size_t)start + block.length > d->t->max) {
            d->stop = -2;
            break;
        }
        if (pwrite(d->t->file, block.data, block.length, start) != block.length) {
            d->stop = -1;
            break;
        }
        if (block.length)
            d->t->stream->block[start / CHUNK] = block.length;
    }
    curl_easy_cleanup(c);
    return NULL;
}
static int ranged(const char *url, struct transfer *t) {
    struct download d = {.url = url, .t = t, .next = 0, .stop = 0, .end = (int)t->max};
    pthread_t workers[JOBS - 1];
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 512 * 1024);
    int n = 0;
    while (n < JOBS - 1 && !pthread_create(&workers[n], &attr, read_blocks, &d))
        n++;
    pthread_attr_destroy(&attr);
    read_blocks(&d);
    for (int i = 0; i < n; ++i)
        pthread_join(workers[i], NULL);
    if (d.stop)
        return d.stop;
    if (d.end >= (int)t->max)
        return -2;
    if (d.end <= 0 || ftruncate(t->file, d.end))
        return -1;
    t->count = d.end;
    return 0;
}
