#define _GNU_SOURCE
#include "network.c"
#include <alsa/asoundlib.h>
#include <fcntl.h>
#include <grp.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <time.h>
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
#include <libswresample/swresample.h>

static int speaker = -1, muted;
static int64_t millis(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
// Only this child owns the ALSA device. It accepts mono PCM, never compressed or network data.
static void pcm_loop(int fd) {
    snd_pcm_t *pcm = NULL;
    int16_t samples[8192];
    ssize_t n;
    while ((n = recv(fd, samples, sizeof samples, 0)) > 0) {
        if (n == 1) {
            if (pcm) {
                snd_pcm_drop(pcm);
                snd_pcm_close(pcm);
                pcm = NULL;
            }
            continue;
        }
        if (!pcm) {
            if (snd_pcm_open(&pcm, "default", SND_PCM_STREAM_PLAYBACK, 0) < 0)
                break;
            if (snd_pcm_set_params(pcm, SND_PCM_FORMAT_S16_LE, SND_PCM_ACCESS_RW_INTERLEAVED, 1,
                                   32000, 1, 110000) < 0)
                break;
        }
        int count = n / 2;
        for (int i = 0; i < count; i++)
            samples[i] /= 3;
        for (int off = 0; off < count;) {
            int r = snd_pcm_writei(pcm, samples + off, count - off);
            if (r < 0 && snd_pcm_recover(pcm, r, 1) >= 0)
                continue;
            if (r <= 0)
                break;
            off += r;
        }
    }
    if (pcm)
        snd_pcm_close(pcm);
    _exit(0);
}
static void open_audio(void) {
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_SEQPACKET, 0, pair))
        return;
    pid_t parent = getpid(), p = fork();
    if (p == 0) {
        if (prctl(PR_SET_PDEATHSIG, SIGTERM) || getppid() != parent)
            _exit(1);
        close(pair[0]);
        close(0);
        close(1);
        pcm_loop(pair[1]);
    }
    close(pair[1]);
    if (p < 0)
        close(pair[0]);
    else
        speaker = pair[0];
}
static void stop_audio(void) {
    if (speaker >= 0)
        send(speaker, ".", 1, MSG_DONTWAIT);
}
static int controls(int64_t *origin) {
    char key;
    int paused = 0;
    int64_t start = millis();
    for (;;) {
        int n = recv(0, &key, 1, paused ? 0 : MSG_DONTWAIT);
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0 && errno == EAGAIN)
            return 0;
        if (n <= 0 || key == '!')
            return -1;
        if (key == 'm')
            muted = !muted;
        if (key == 'p') {
            paused = !paused;
            if (paused)
                stop_audio();
            else
                *origin += millis() - start;
        }
    }
}
static AVCodecContext *open_codec(AVStream *st) {
    const AVCodec *codec = avcodec_find_decoder(st->codecpar->codec_id);
    if (!codec)
        return NULL;
    AVCodecContext *c = avcodec_alloc_context3(codec);
    if (!c)
        return NULL;
    c->thread_count = 2;
    c->max_pixels = 1280 * 720;
    if (avcodec_parameters_to_context(c, st->codecpar) < 0 || avcodec_open2(c, codec, NULL) < 0)
        avcodec_free_context(&c);
    return c;
}
#include "stream.h"
static int play(struct transfer *t) {
    AVFormatContext *fmt = avformat_alloc_context();
    AVIOContext *io = NULL;
    AVCodecContext *video = NULL, *audio = NULL;
    AVFrame *frame = av_frame_alloc();
    AVPacket *pkt = av_packet_alloc();
    struct SwsContext *sc = NULL;
    struct SwrContext *res = NULL;
    AVChannelLayout mono = AV_CHANNEL_LAYOUT_MONO;
    int status = -4, frames = 0;
    if (!fmt || !pkt || !frame)
        goto done;
    uint8_t *buffer = av_malloc(32768);
    if (!buffer)
        goto done;
    io = avio_alloc_context(buffer, 32768, 0, t, stream_read, NULL, stream_seek);
    if (!io) {
        av_free(buffer);
        goto done;
    }
    fmt->pb = io;
    // Stop the MOV header scan at mdat instead of probing the end of a growing file.
    fmt->flags |= AVFMT_FLAG_CUSTOM_IO | AVFMT_FLAG_IGNIDX;
    fmt->probesize = 192 * 1024;
    fmt->max_analyze_duration = 500000;
    if (avformat_open_input(&fmt, NULL, NULL, NULL) < 0 ||
        avformat_find_stream_info(fmt, NULL) < 0)
        goto done;
    int vi = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
    int ai = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);
    if (vi < 0 || !(video = open_codec(fmt->streams[vi])))
        goto done;
    if (ai >= 0)
        audio = open_codec(fmt->streams[ai]);
    int w = video->width, h = video->height;
    if (w < 1 || h < 1 || w > 1280 || h > 1280)
        goto done;
    int width = 240, height = (int)(240LL * h / w);
    if (height > 230) {
        height = 230;
        width = (int)(230LL * w / h);
    }
    width &= ~1;
    height &= ~1;
    if (width < 2 || height < 2)
        goto done;
    static uint8_t rgb[240 * 230 * 2 + 128];
    struct stream *s = t->stream;
    s->origin = millis();
    int64_t next = 0;
    while (av_read_frame(fmt, pkt) >= 0) {
        int v = pkt->stream_index == vi;
        AVCodecContext *ctx = v ? video : pkt->stream_index == ai ? audio : NULL;
        int skip = !ctx || avcodec_send_packet(ctx, pkt) < 0;
        av_packet_unref(pkt);
        if (skip)
            continue;
        while (avcodec_receive_frame(ctx, frame) >= 0) {
            if (controls(&s->origin)) {
                status = -3;
                goto done;
            }
            int64_t pts = frame->best_effort_timestamp;
            if (pts == AV_NOPTS_VALUE)
                pts = millis() - s->origin;
            else
                pts =
                    av_rescale_q(pts, fmt->streams[v ? vi : ai]->time_base, (AVRational){1, 1000});
            if (pts < 0)
                pts = 0;
            if (pts > millis() - s->origin + 3000)
                s->origin = millis() - pts;
            if (!v) {
                if (!res &&
                    (swr_alloc_set_opts2(&res, &mono, AV_SAMPLE_FMT_S16, 32000, &frame->ch_layout,
                                         frame->format, frame->sample_rate, 0, NULL) < 0 ||
                     swr_init(res) < 0))
                    goto done;
                int16_t samples[8192];
                uint8_t *dst = (uint8_t *)samples;
                int nr = swr_convert(res, &dst, 8192, (const uint8_t **)frame->extended_data,
                                     frame->nb_samples);
                if (nr > 0 && !muted && speaker >= 0)
                    send(speaker, samples, nr * 2, MSG_DONTWAIT);
                continue;
            }
            if (pts < next || (frames && pts + 180 < millis() - s->origin))
                continue;
            next = pts + 75;
            int64_t remaining;
            while ((remaining = pts + s->origin - millis()) > 0) {
                usleep((remaining > 35 ? 35 : remaining) * 1000);
                if (controls(&s->origin)) {
                    status = -3;
                    goto done;
                }
            }
            sc = sws_getCachedContext(sc, frame->width, frame->height, frame->format, width, height,
                                      AV_PIX_FMT_RGB565LE, SWS_FAST_BILINEAR, NULL, NULL, NULL);
            uint8_t *out[4] = {rgb};
            int stride[4] = {width * 2};
            if (!sc || sws_scale(sc, (const uint8_t *const *)frame->data, frame->linesize, 0,
                                 frame->height, out, stride) != height)
                goto done;
            if (number((width << 16) | height) || number(pts / 1000) ||
                sendall(1, rgb, width * height * 2))
                goto done;
            frames++;
            s->frames = frames;
        }
    }
    if (frames)
        status = s->done && s->result ? -5 : 0;
done:
    stop_audio();
    av_frame_free(&frame);
    av_packet_free(&pkt);
    swr_free(&res);
    sws_freeContext(sc);
    avcodec_free_context(&video);
    avcodec_free_context(&audio);
    avformat_close_input(&fmt);
    if (io) av_freep(&io->buffer);
    avio_context_free(&io);
    return status;
}
int main(int argc, char **argv) {
    signal(SIGPIPE, SIG_IGN);
    pid_t parent = getppid();
    if (argc == 2 && !strcmp(argv[1], "normal"))
        open_audio();
    char tmp[] = "/run/np.XXXXXX";
    int fd = mkstemp(tmp);
    if (fd < 0 || unlink(tmp) || fchown(fd,11003,3003) || chdir("/") || setgroups(0, NULL) || setgid(3003) ||
        setuid(11003) || prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) ||
        prctl(PR_SET_PDEATHSIG, SIGKILL) || parent != getppid())
        return 2;
    struct rlimit lim = {196 * 1024 * 1024, 196 * 1024 * 1024};
    if (setrlimit(RLIMIT_AS, &lim))
        return 2;
    av_log_set_level(AV_LOG_ERROR);
    av_max_alloc(32 * 1024 * 1024);
    curl_global_init(CURL_GLOBAL_DEFAULT);
    setvbuf(stdin, NULL, _IONBF, 0);
    char request[16384];
    while (fgets(request, sizeof request, stdin)) {
        char *op = request;
        while (*op == '!' || *op == 'p' || *op == 'm')
            op++;
        if (!strchr(op, '\n'))
            return 2;
        op[strcspn(op, "\n")] = 0;
        if (*op == 'G') {
            static unsigned char reply[2097152];
            struct transfer t = {.buf = reply, .max = sizeof reply, .file = -1};
            int rc = get(op + 1, &t);
            if (number(rc ? rc : (int)t.count) || (!rc && sendall(1, reply, t.count)))
                break;
        } else if (*op == 'V') {
            if (ftruncate(fd, 0) || lseek(fd, 0, SEEK_SET) < 0)
                break;
            muted = 0;
            int rc = stream_video(fd, op + 1);
            if (ftruncate(fd, 0) || number(rc))
                break;
        } else
            break;
    }
    return 0;
}
