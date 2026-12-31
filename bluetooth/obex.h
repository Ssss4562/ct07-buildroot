// One Object Push transaction. UTF-16BE Name, 32-bit Length and bounded Body.
#pragma once
#include <iconv.h>
#include "../src/text-copy.h"
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include <errno.h>
#define OPP_PACKET 4096
#define OPP_MAX (512u * 1024 * 1024)
struct obex_headers {
    char name[240];
    uint32_t length, connection;
    int has_size, has_id, end;
    const uint8_t *body;
    size_t bytes;
};
static unsigned ob16(const uint8_t *p) { return (unsigned)p[0] * 256 + p[1]; }
static void obput(uint8_t *p, uint32_t n) {
    p[0] = n >> 8;
    p[1] = n;
}
static void ob32(uint8_t *p, uint32_t n) {
    obput(p, n >> 16);
    obput(p + 2, n);
}
static int ob_convert(int encode, const void *src, size_t len, void *dst, size_t cap) {
    iconv_t cd = iconv_open(encode ? "UTF-16BE" : "UTF-8", encode ? "UTF-8" : "UTF-16BE");
    if (cd == (iconv_t)-1)
        return -1;
    char *from = (char *)src, *to = dst;
    size_t left = cap;
    size_t rc = iconv(cd, &from, &len, &to, &left);
    iconv_close(cd);
    return rc || len ? -1 : (int)(cap - left);
}
static int ob_name(const char *s) {
    if (!*s || *s == '.' || strpbrk(s, "/\\:") || strlen(s) >= 240)
        return 0;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++)
        if (*p < 32 || *p == 127)
            return 0;
    return 1;
}
static int ob_headers(const uint8_t *p, size_t n, struct obex_headers *h) {
    memset(h, 0, sizeof *h);
    while (n) {
        unsigned tag = p[0], type = tag >> 6;
        if (n < (type == 2 ? 2 : 3))
            return 0;
        size_t len = type == 2 ? 2 : type == 3 ? 5 : ob16(p + 1);
        if (len > n || (type < 2 && len < 3))
            return 0;
        if (tag == 1) {
            if (*h->name || len < 7 || !(len & 1) || ob16(p + len - 2))
                return 0;
            int k = ob_convert(0, p + 3, len - 5, h->name, sizeof h->name - 1);
            if (k < 1 || memchr(h->name, 0, k) || !ob_name(h->name))
                return 0;
        } else if (tag == 0xc3 || tag == 0xcb) {
            uint32_t v = (ob16(p + 1) << 16) | ob16(p + 3);
            if (tag == 0xcb) {
                h->connection = v;
                h->has_id = 1;
            } else {
                if (h->has_size || v > OPP_MAX)
                    return 0;
                h->length = v;
                h->has_size = 1;
            }
        } else if (tag == 0x48 || tag == 0x49) {
            if (h->body)
                return 0;
            h->body = p + 3;
            h->bytes = len - 3;
            h->end = tag == 0x49;
        }
        n -= len;
        p += len;
    }
    return 1;
}
static int ob_metadata(uint8_t *p, int cap, const char *name, uint32_t bytes) {
    if (cap < 10 || !ob_name(name) || bytes > OPP_MAX)
        return -1;
    int n = ob_convert(1, name, strlen(name) + 1, p + 3, cap - 8);
    if (n < 0)
        return -1;
    p[0] = 1;
    obput(p + 1, n + 3);
    p[n + 3] = 0xc3;
    ob32(p + n + 4, bytes);
    return n + 8;
}
struct inbox {
    int dir, fd;
    char name[256], part[64];
    uint32_t expected, done;
};
static void inbox_close(struct inbox *b) {
    if (b->fd >= 0) {
        close(b->fd);
        unlinkat(b->dir, b->part, 0);
    }
    if (b->dir >= 0)
        close(b->dir);
    b->fd = b->dir = -1;
}
static int inbox_begin(struct inbox *b, const char *dir, const char *name, uint32_t size) {
    if (!ob_name(name) || size > OPP_MAX)
        return 0;
    if (mkdir(dir, 0700) && errno != EEXIST)
        return 0;
    b->dir = open(dir, O_DIRECTORY | O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (b->dir < 0)
        return 0;
    struct statvfs v;
    if (fstatvfs(b->dir, &v) || (uint64_t)v.f_frsize * v.f_bavail < size + 4u * 1024 * 1024)
        goto bad;
    snprintf(b->part, sizeof b->part, ".incoming-%ld", (long)getpid());
    b->fd = openat(b->dir, b->part, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (b->fd < 0)
        goto bad;
    if (!copy_text(b->name, sizeof b->name, name)) goto bad;
    b->expected = size;
    b->done = 0;
    return 1;
bad:
    inbox_close(b);
    return 0;
}
static int inbox_write(struct inbox *b, const void *p, size_t n, int last) {
    if (b->fd < 0 || n > b->expected - b->done)
        return 0;
    if (n && write(b->fd, p, n) != (ssize_t)n)
        return 0;
    b->done += n;
    if (!last)
        return 1;
    if (b->done != b->expected || fsync(b->fd))
        return 0;
    for (int i = 0; i < 100; i++) {
        char dest[256];
        if (i)
            snprintf(dest, sizeof dest, "%d-%.239s", i, b->name);
        else
            copy_text(dest, sizeof dest, b->name);
        if (!linkat(b->dir, b->part, b->dir, dest, 0)) {
            fsync(b->dir);
            inbox_close(b);
            return 1;
        }
        if (errno != EEXIST)
            return 0;
    }
    return 0;
}
