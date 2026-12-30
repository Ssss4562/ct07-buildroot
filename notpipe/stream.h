// One network producer, one FFmpeg reader. Never expose holes in the temporary file.
static int play(struct transfer *t);
static void *stream_fetch(void *arg) {
    struct transfer *t = arg;
    struct stream *s = t->stream;
    s->result = get(s->url, t);
    if (!s->result)
        s->size = s->contiguous = (int)t->count;
    s->done = 1;
    return NULL;
}
static int available(struct stream *s) {
    int n = s->contiguous;
    while (n < VIDEO_LIMIT && n % CHUNK == 0) {
        int len = s->block[n / CHUNK];
        if (!len) break;
        n += len;
    }
    return n;
}
static int wait_data(struct transfer *t, int need) {
    struct stream *s = t->stream;
    int64_t start = millis();
    int buffering = 0;
    while (!s->done && available(s) < need) {
        int n = available(s);
        if (!s->frames && n / 65536 > s->progress) {
            s->progress = n / 65536;
            if (number(-100 - n / 1024)) t->cancel = 1;
        }
        if (s->frames && !buffering && millis() - start >= 300) {
            buffering = 1;
            if (number(-6)) t->cancel = 1;
        }
        int64_t unused = 0;
        if (t->cancel || controls(&unused)) {
            t->cancel = 1;
            return AVERROR_EXIT;
        }
        usleep(20000);
    }
    // Do not skip the frames which arrived during a stall or pause.
    s->origin += millis() - start;
    return available(s);
}
static int stream_read(void *opaque, uint8_t *buf, int len) {
    struct transfer *t = opaque;
    struct stream *s = t->stream;
    int n = available(s);
    if (n <= s->pos && !s->done) {
        int refill = s->frames ? CHUNK * 3 : 1;
        n = wait_data(t, s->pos + refill);
        if (n < 0) return n;
    }
    if (s->pos >= n)
        return s->done && s->result ? AVERROR(EIO) : AVERROR_EOF;
    if (len > n - s->pos) len = n - s->pos;
    ssize_t r = pread(t->file, buf, len, s->pos);
    if (r <= 0) return AVERROR(EIO);
    s->pos += r;
    return r;
}
static int64_t stream_seek(void *opaque, int64_t offset, int whence) {
    struct transfer *t = opaque;
    struct stream *s = t->stream;
    int size = s->size;
    whence &= ~AVSEEK_FORCE;
    if (whence == AVSEEK_SIZE) return size ? size : AVERROR(ENOSYS);
    if (offset < -VIDEO_LIMIT || offset > VIDEO_LIMIT) return AVERROR(EINVAL);
    if (whence == SEEK_CUR) offset += s->pos;
    else if (whence == SEEK_END && size) offset += size;
    else if (whence != SEEK_SET) return AVERROR(ENOSYS);
    if (offset < 0 || offset > (size ? size : VIDEO_LIMIT)) return AVERROR(EINVAL);
    return s->pos = (int)offset;
}
static int stream_video(int fd, const char *url) {
    struct stream s = {.url = url};
    struct transfer t = {.file = fd, .max = VIDEO_LIMIT, .stream = &s};
    pthread_t loader;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 512 * 1024);
    int err = pthread_create(&loader, &attr, stream_fetch, &t);
    pthread_attr_destroy(&attr);
    if (err) return -1;
    int n = wait_data(&t, CHUNK * 5);
    int rc = n > 0 ? play(&t) : -1;
    int done = s.done;
    int cancelled = t.cancel == 1;
    t.cancel = 1;
    pthread_join(loader, NULL);
    if (cancelled || rc == -3) return -3;
    if (done && s.result) return s.frames ? -5 : s.result;
    return rc;
}
