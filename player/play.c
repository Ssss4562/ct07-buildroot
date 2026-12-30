// Local files only. fd 3 is the selected file. fd 0 is a private control socket.
#define _GNU_SOURCE
#include "protocol.h"
#include "aligned.h"
#include "../audio/jack.h"
#include <alsa/asoundlib.h>
#include <fcntl.h>
#include <grp.h>
#include <poll.h>
#include <signal.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
#include <libswresample/swresample.h>

static volatile sig_atomic_t stop;
static void interrupt(int sig) {
    (void)sig;
    stop = 1;
}
static int64_t ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
static int read_file(void *ctx, uint8_t *buf, int size) {
    (void)ctx;
    int n = read(3, buf, size);
    return n < 0 ? AVERROR(errno) : n ? n : AVERROR_EOF;
}
static int64_t seek_file(void *ctx, int64_t offset, int whence) {
    (void)ctx;
    if (whence & AVSEEK_SIZE) {
        struct stat st;
        return fstat(3, &st) ? AVERROR(errno) : st.st_size;
    }
    off_t r = lseek(3, offset, whence & ~AVSEEK_FORCE);
    return r < 0 ? AVERROR(errno) : r;
}
static int interrupted(void *ctx) {
    (void)ctx;
    return stop;
}
static int speaker = -1;
static void close_pcm(snd_pcm_t **pcm) {
    if (*pcm) {
        snd_pcm_drop(*pcm);
        snd_pcm_close(*pcm);
        *pcm = NULL;
    }
}
static int write_pcm(void *ctx, const int16_t *samples, unsigned frames) {
    snd_pcm_t *pcm = ctx;
    while (frames && !stop) {
        snd_pcm_sframes_t written = snd_pcm_writei(pcm, samples, frames);
        if (written < 0 && snd_pcm_recover(pcm, written, 1) >= 0)
            continue;
        if (written <= 0 || written % 16)
            return -1;
        samples += 2 * written;
        frames -= written;
    }
    return 0;
}
// Only the PCM sink needs access to the sound device. It never parses a media file.
static int bluetooth_socket(void) {
    struct sockaddr_un a = {.sun_family=AF_UNIX, .sun_path="/run/bt-pcm"};
    if (access(a.sun_path,F_OK)) return -1;
    int s = socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC|SOCK_NONBLOCK,0);
    if (s >= 0 && connect(s,(struct sockaddr *)&a,sizeof a)) {
        close(s);
        return -1;
    }
    return s;
}
static int sink(int fd, int silence, int level) {
    snd_pcm_t *pcm = NULL;
    int16_t block[8192 * 2];
    struct dl1_output out = {0};
    int bt = bluetooth_socket();
    int ok = 0, wired = bt >= 0 ? 2 : jack_connected(), blocked = 0;
    if (setenv("ALSA_CONFIG_PATH", "/usr/share/alsa/alsa.conf:/ct07-system/ct07-player/wired.conf",
               1))
        return 1;
    for (;;) {
        struct pollfd input = {.fd = fd, .events = POLLIN};
        int ready = poll(&input, 1, 80);
        if (stop || ready < 0)
            break;
        if (bt >= 0 && access("/run/bt-pcm", F_OK)) {
            close(bt);
            bt = -1;
        }
        if (bt < 0) bt = bluetooth_socket();
        int now = bt >= 0 ? 2 : jack_connected();
        if (now != wired && now >= 0) {
            close_pcm(&pcm);
            out.used = 0;
            if (wired > 0 && now != 2) {
                // Refuse to send queued audio to the speaker until explicit resume.
                blocked = 1;
                if (send(fd, "P", 1, MSG_NOSIGNAL) != 1)
                    break;
            }
            wired = now;
        }
        if (!ready)
            continue;
        int n = recv(fd, block, sizeof block, 0);
        if (n <= 0 || stop)
            break;
        if (n == 1) {
            if (*(uint8_t *)block >= '1' && *(uint8_t *)block <= '5')
                level = *(uint8_t *)block - '0';
            else if (*(uint8_t *)block == 'c')
                blocked = 0;
            else {
                close_pcm(&pcm);
                if (bt >= 0) send(bt, ".", 1, MSG_NOSIGNAL);
                out.used = 0;
            }
            continue;
        }
        if (blocked || wired < 0)
            continue;
        if (silence) memset(block, 0, n);
        if (bt >= 0) {
            static const int gain[] = {0, 29, 145, 457, 725, 1024};
            for (int i=0; i<n/2; i++) block[i] = block[i] * gain[level] / 1024;
            struct pollfd writable = {bt, POLLOUT, 0};
            if (poll(&writable,1,160) <= 0 || send(bt,block,n,MSG_NOSIGNAL) != n) {
                close(bt);
                bt = -1;
                blocked = 1;
                if (send(fd,"P",1,MSG_NOSIGNAL) != 1) break;
            }
            continue;
        }
        if (!pcm && (snd_pcm_open(&pcm, wired ? "ct07_headphones" : "default",
                                  SND_PCM_STREAM_PLAYBACK, 0) < 0 ||
                     snd_pcm_set_params(pcm, SND_PCM_FORMAT_S16_LE, SND_PCM_ACCESS_RW_INTERLEAVED,
                                        2, 48000, 1, 100000) < 0)) {
            ok = 1;
            break;
        }

        if (n % 4 || dl1_push(&out, block, n / 4, write_pcm, pcm)) {
            ok = 1;
            break;
        }
    }
    if (bt >= 0) {
        if (stop || ok) send(bt, ".", 1, MSG_NOSIGNAL);
        close(bt);
    }
    if (pcm) {
        if (!stop && !ok && dl1_finish(&out, write_pcm, pcm))
            ok = 1;
        if (!stop && !ok) {
            // At EOF the DL1 interrupt keeps consuming whole periods. Replace
            // the ring with silence as the final samples play, then stop it
            // before the next interrupt can read past the data we supplied.
            snd_pcm_uframes_t buffer, period;
            if (snd_pcm_get_params(pcm, &buffer, &period) < 0 || !buffer || buffer > 48000) {
                snd_pcm_drain(pcm);
            } else {
                memset(out.samples, 0, sizeof out.samples);
                for (snd_pcm_uframes_t i = 0; i < buffer && !stop; i += DL1_FRAMES) {
                    if (write_pcm(pcm, out.samples, DL1_FRAMES)) {
                        ok = 1;
                        break;
                    }
                }
            }
        }
        snd_pcm_drop(pcm);
        snd_pcm_close(pcm);
    }
    return ok;
}
static AVCodecContext *decoder(AVStream *st) {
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
static AVFormatContext *fmt;
static AVCodecContext *vc, *ac;
static struct SwsContext *scale;
static SwrContext *res;
static struct play_frame output;
#include "cover.h"
#define state output.status
static int64_t origin, last_report, next_frame, first_time;
static int target, preview;
static int position(void) {
    int64_t t = state.paused ? state.elapsed : ms() - origin;
    return av_clip64(t, 0, state.length ? state.length : INT32_MAX);
}
static void report(int w, int h) {
    state.elapsed = position();
    state.width = w;
    state.height = h;
    last_report = ms();
    if (send(0, &output, sizeof state + 2 * w * h, MSG_DONTWAIT | MSG_NOSIGNAL) < 0 &&
        errno != EAGAIN)
        stop = 1;
}
// Return 1 to discard pending packets after seeking, -1 to stop.
static int control(int64_t due) {
    for (;;) {
        if (stop)
            return -1;
        if (!state.paused && ms() - last_report >= 250)
            report(0, 0);
        struct pollfd p[] = {{0, POLLIN, 0}, {speaker, POLLIN, 0}};
        int wait = state.paused && !preview ? 100 : av_clip64(due - (ms() - origin), 0, 40);
        int rc = poll(p, 2, wait);
        if (rc < 0 && errno == EINTR)
            continue;
        if (rc < 0 || (p[0].revents & (POLLERR | POLLNVAL | POLLHUP)))
            return -1;
        if (!rc) {
            if ((!state.paused || preview) && due <= ms() - origin)
                return 0;
            continue;
        }
        char key;
        if (p[1].revents) {
            if (recv(speaker, &key, 1, 0) != 1) {
                close(speaker);
                speaker = -1;
                return -1;
            }
            if (key != 'P' || state.paused)
                continue;
            key = 'p';
        } else if (recv(0, &key, 1, 0) != 1 || key == '!')
            return -1;
        int pos = position();
        if (key >= '1' && key <= '5' && speaker >= 0)
            send(speaker, &key, 1, MSG_NOSIGNAL);
        if (key == 'p') {
            state.elapsed = pos;
            state.paused = !state.paused;
            if (!state.paused) {
                origin = ms() - pos;
                preview = 0;
                if (speaker >= 0)
                    send(speaker, "c", 1, MSG_NOSIGNAL);
            } else if (speaker >= 0)
                send(speaker, ".", 1, MSG_DONTWAIT);
            report(0, 0);
        } else if (key == 'R' || key == 'L') {
            int next = av_clip64((int64_t)pos + (key == 'R' ? 10000 : -10000), 0,
                                 state.length ? FFMAX(0, state.length - 500) : INT32_MAX);
            int64_t stamp = first_time + 1000LL * next;
            if (fmt && av_seek_frame(fmt, -1, stamp, AVSEEK_FLAG_BACKWARD) < 0) {
                state.seek_failed = 1;
                report(0, 0);
                continue;
            }
            if (vc)
                avcodec_flush_buffers(vc);
            if (ac)
                avcodec_flush_buffers(ac);
            swr_free(&res);
            if (speaker >= 0)
                send(speaker, ".", 1, MSG_DONTWAIT);
            state.seek_failed = 0;
            state.elapsed = target = next;
            origin = ms() - next;
            preview = state.paused && vc;
            next_frame = next;
            report(0, 0);
            return 1;
        }
    }
}
#include "midi.h"
static int video_frame(AVFrame *fr) {
    int w = fr->width, h = fr->height;
    if (w <= 0 || h <= 0 || w > 1280 || h > 1280)
        return -1;
    int width = 240, height = 240 * h / w;
    if (height > 320) {
        height = 320;
        width = 320 * w / h;
    }
    width &= ~1;
    height &= ~1;
    if (width < 2 || height < 2)
        return -1;
    scale = sws_getCachedContext(scale, w, h, fr->format, width, height, AV_PIX_FMT_RGB565LE,
                                 SWS_FAST_BILINEAR, NULL, NULL, NULL);
    static uint16_t pixels[240 * 320 + 64];
    uint8_t *dst[4] = {(uint8_t *)pixels};
    int stride[4] = {2 * width};
    if (!scale || sws_scale(scale, (const uint8_t *const *)fr->data, fr->linesize, 0, h, dst,
                            stride) != height)
        return -1;
    memcpy(output.rgb, pixels, width * height * 2);
    report(width, height);
    preview = 0;
    return 0;
}
static int audio_frame(AVFrame *fr) {
    AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
    if (!res) {
        if (swr_alloc_set_opts2(&res, &stereo, AV_SAMPLE_FMT_S16, 48000, &fr->ch_layout, fr->format,
                                fr->sample_rate, 0, NULL) < 0)
            return -1;
        if (fr->ch_layout.nb_channels == 1 && swr_set_matrix(res, (double[]){1, 1}, 1) < 0)
            return -1;
        if (swr_init(res) < 0)
            return -1;
    }
    int16_t samples[8192 * 2];
    uint8_t *dst = (uint8_t *)samples;
    int count = swr_convert(res, &dst, 8192, (const uint8_t **)fr->extended_data, fr->nb_samples);
    if (count < 0)
        return -1;
    if (count && speaker >= 0 && send(speaker, samples, count * 4, MSG_NOSIGNAL) < 0)
        return -1;
    return 0;
}
static int play(void) {
    fmt = avformat_alloc_context();
    AVPacket *pkt = av_packet_alloc();
    AVFrame *fr = av_frame_alloc();
    uint8_t *buf = av_malloc(65536);
    if (!fmt || !pkt || !fr || !buf)
        return 4;
    fmt->pb = avio_alloc_context(buf, 65536, 0, NULL, read_file, NULL, seek_file);
    if (!fmt->pb)
        return 4;
    fmt->flags |= AVFMT_FLAG_CUSTOM_IO;
    fmt->interrupt_callback.callback = interrupted;
    fmt->probesize = 2 * 1024 * 1024;
    fmt->max_analyze_duration = 3 * AV_TIME_BASE;
    fmt->max_streams = 24;
    if (avformat_open_input(&fmt, NULL, NULL, NULL) < 0 || avformat_find_stream_info(fmt, NULL) < 0)
        return 2;
    int vi = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
    int ai = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);
    if (vi >= 0 && !(fmt->streams[vi]->disposition & AV_DISPOSITION_ATTACHED_PIC)) {
        vc = decoder(fmt->streams[vi]);
        if (!vc)
            return 2;
    } else
        vi = -1;
    if (ai >= 0)
        ac = decoder(fmt->streams[ai]);
    if (!vc && !ac)
        return 2;
    state.video = !!vc;
    state.length = av_clip64(fmt->duration > 0 ? fmt->duration / 1000 : 0, 0, INT32_MAX);
    first_time = fmt->start_time == AV_NOPTS_VALUE ? 0 : fmt->start_time;
    int side = !vc && album_art() ? COVER_SIDE : 0;
    origin = ms();
    report(side, side);
    int played = 0, draining = 0;
    for (;;) {
        int action = control(-1);
        if (action < 0)
            return 0;
        if (action > 0)
            draining = 0;
        int idx;
        if (!draining && av_read_frame(fmt, pkt) < 0)
            draining = 1;
        if (draining > 2)
            break;
        if (draining)
            idx = draining++ == 1 ? vi : ai;
        else
            idx = pkt->stream_index;
        int video = idx == vi;
        AVCodecContext *c = video ? vc : idx == ai ? ac : NULL;
        int skip = !c || avcodec_send_packet(c, draining ? NULL : pkt) < 0;
        av_packet_unref(pkt);
        if (skip)
            continue;
        while (avcodec_receive_frame(c, fr) >= 0) {
            int64_t pts = fr->best_effort_timestamp;
            if (pts == AV_NOPTS_VALUE)
                pts = position();
            else
                pts =
                    (av_rescale_q(pts, fmt->streams[idx]->time_base, AV_TIME_BASE_Q) - first_time) /
                    1000;
            if (pts < target - (video ? 45 : 25))
                continue;
            if (pts > ms() - origin + 3000)
                origin = ms() - pts;
            if (video && !preview &&
                (pts < next_frame - 45 || (played && pts + 220 < ms() - origin)))
                continue;
            if (preview && !video)
                continue;
            // Keep the full hardware buffer fed through decoder and SD card jitter.
            action = control(video ? pts : pts - (vc ? 95 : 145));
            if (action < 0)
                return 0;
            if (action > 0) {
                draining = 0;
                break;
            }
            if (video) {
                if (video_frame(fr))
                    return 2;
                next_frame = pts + 80;
            } else if (audio_frame(fr))
                return 3;
            played = 1;
        }
    }
    return played ? 0 : 2;
}
int main(int argc, char **argv) {
    int check = argc > 1 && !strcmp(argv[1], "--check");
    int silence = argc > 1 && !strcmp(argv[1], "--silence");
    if (argc > 2 && !strcmp(argv[2], "--art")) art_fd = 4;
    av_log_set_level(AV_LOG_ERROR);
    signal(SIGPIPE, SIG_IGN);
    struct sigaction sa = {.sa_handler = interrupt};
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);
    struct stat st;
    if (fstat(3, &st) || !S_ISREG(st.st_mode))
        return 2;
    pid_t parent = getppid(), sink_pid = -1;
    if (!check) {
        int pair[2];
        if (socketpair(AF_UNIX, SOCK_SEQPACKET, 0, pair))
            return 3;
        pid_t self = getpid();
        sink_pid = fork();
        if (!sink_pid) {
            if (prctl(PR_SET_PDEATHSIG, SIGTERM) || getppid() != self)
                _exit(1);
            close(3);
            // ALSA may open new descriptors. Keep stdin occupied.
            dup2(2, 0);
            close(pair[0]);
            int level = argc > 1 ? atoi(argv[1]) : 3;
            _exit(sink(pair[1], silence, level >= 1 && level <= 5 ? level : 3));
        }
        if (sink_pid < 0)
            return 3;
        close(pair[1]);
        speaker = pair[0];
    }
    // Open only the fixed, installed sound bank before entering the empty root.
    unsigned char magic[4];
    int midi = pread(3, magic, 4, 0) == 4 && !memcmp(magic, "MThd", 4);
    int bank = midi ? open("/ct07-system/ct07-player/TimGM6mb.sf2",
                           O_RDONLY | O_CLOEXEC | O_NOFOLLOW) : -1;
    struct rlimit mem = {224 << 20, 224 << 20};
    if (!geteuid()) {
        if ((mkdir("/run/ct07-play-empty", 0700) && errno != EEXIST) ||
            chroot("/run/ct07-play-empty") || chdir("/") || setrlimit(RLIMIT_AS, &mem) ||
            setgroups(0, NULL) || setgid(11005) || setuid(11005) ||
            prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0))
            return 4;
    }
    if (prctl(PR_SET_PDEATHSIG, SIGTERM) || getppid() != parent)
        return 4;
    int rc = midi ? midi_play(bank, st.st_size) : play();
    if (bank >= 0) close(bank);
    if (sink_pid > 0) {
        if (speaker < 0)
            rc = 3;
        if (stop || rc)
            send(speaker, ".", 1, MSG_DONTWAIT);
        close(speaker);
        int status = 0;
        while (waitpid(sink_pid, &status, 0) < 0 && errno == EINTR) {
        }
        if (status && !rc)
            rc = 3;
    }
    return stop ? 0 : rc;
}
