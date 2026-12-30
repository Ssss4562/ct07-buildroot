#include <sys/socket.h>
#include <sys/un.h>
#include "classic/a2dp_source.h"
#include "classic/avdtp_util.h"
#include "classic/sdp_server.h"
#include "classic/btstack_sbc_bluedroid.h"

// The player feeds 48 kHz stereo. Queue at most 1/3 s, independent of SD/decoder jitter.
#define PCM_FRAMES 16384u
static struct {
    int fd, rate, configured, pending, live, ticking;
    uint16_t cid;
    uint8_t seid;
    uint32_t timestamp, last_ms, credits, head, used, phase;
    int16_t pcm[PCM_FRAMES][2];
    btstack_timer_source_t timer, timeout;
    btstack_data_source_t input;
    btstack_sbc_encoder_bluedroid_t encoder;
    const btstack_sbc_encoder_t *sbc;
} stream = {.fd = -1};

static int configure_sbc(int rate, int pool, int mode) {
    if ((rate != 44100 && rate != 48000) || pool < 2 || pool > 51 ||
        (mode != SBC_CHANNEL_MODE_STEREO && mode != SBC_CHANNEL_MODE_JOINT_STEREO))
        return 0;
    stream.sbc = btstack_sbc_encoder_bluedroid_init_instance(&stream.encoder);
    stream.rate = rate;
    if (stream.sbc->configure(&stream.encoder, SBC_MODE_STANDARD, 16, 8,
                              SBC_ALLOCATION_METHOD_LOUDNESS, rate, pool, mode))
        return 0;
    uint8_t scratch[256];
    int16_t zero[256] = {0};
    stream.sbc->encode_signed_16(&stream.encoder, zero, scratch);
    return stream.sbc->sbc_buffer_length(&stream.encoder) > 0;
}

static void queue_pcm(const int16_t *samples, unsigned frames) {
    for (unsigned i = 0; i < frames; i++) {
        if (stream.used == PCM_FRAMES) {
            stream.head = (stream.head + 1) % PCM_FRAMES;
            stream.used--;
        }
        memcpy(stream.pcm[(stream.head + stream.used++) % PCM_FRAMES], samples + 2 * i, 4);
    }
}

static void encode_frame(uint8_t *out) {
    int16_t block[256] = {0};
    for (unsigned i = 0; i < 128 && stream.used; i++) {
        int16_t *a = stream.pcm[stream.head];
        int16_t *b = stream.used > 1 ? stream.pcm[(stream.head + 1) % PCM_FRAMES] : a;
        for (int c = 0; c < 2; c++)
            block[2 * i + c] = a[c] + (b[c] - a[c]) * (int)stream.phase / stream.rate;
        stream.phase += 48000;
        unsigned skip = stream.phase / stream.rate;
        stream.phase %= stream.rate;
        if (skip > stream.used)
            skip = stream.used;
        stream.head = (stream.head + skip) % PCM_FRAMES;
        stream.used -= skip;
    }
    stream.sbc->encode_signed_16(&stream.encoder, block, out);
}

static void pcm_input(btstack_data_source_t *src, btstack_data_source_callback_type_t type) {
    (void)src;
    (void)type;
    int16_t buf[8192 * 2];
    int n = recv(stream.fd, buf, sizeof buf, MSG_TRUNC);
    if (n == 1)
        stream.used = stream.phase = 0;
    if (n > 0 && n <= (int)sizeof buf && !(n % 4))
        queue_pcm(buf, n / 4);
    if (stream.used && !stream.ticking) {
        stream.ticking = 1;
        stream.last_ms = btstack_run_loop_get_time_ms();
        btstack_run_loop_set_timer(&stream.timer, 6);
        btstack_run_loop_add_timer(&stream.timer);
    }
}

static void stop_audio(void) {
    if (stream.fd >= 0) {
        btstack_run_loop_remove_timer(&stream.timer);
        btstack_run_loop_remove_data_source(&stream.input);
        close(stream.fd);
        stream.fd = -1;
        unlink("/run/bt-pcm");
    }
    stream.ticking = stream.live = stream.pending = stream.used = stream.phase = stream.credits = 0;
}

static void audio_failed(const char *msg) {
    uint16_t cid = stream.cid;
    stream.cid = stream.configured = 0;
    btstack_run_loop_remove_timer(&stream.timeout);
    stop_audio();
    if (cid)
        a2dp_source_disconnect(cid);
    gap_set_bondable_mode(0);
    pairing = confirm = 0;
    publish(msg);
}
static void audio_deadline(btstack_timer_source_t *timer) {
    (void)timer;
    audio_failed("Нет связи A2DP");
}
static void send_sbc(void) {
    stream.pending = 0;
    if (!stream.live || !stream.used)
        return;
    uint8_t packet[1000];
    int mtu = a2dp_max_media_payload_size(stream.cid, stream.seid);
    int len = stream.sbc->sbc_buffer_length(&stream.encoder);
    if (mtu > (int)sizeof packet)
        mtu = sizeof packet;
    if (len <= 0 || mtu <= len) {
        audio_failed("Ошибка MTU");
        return;
    }
    int frames = 0;
    while (stream.credits >= 128000 && frames < 15 && 1 + (frames + 1) * len <= mtu &&
           stream.used) {
        encode_frame(packet + 1 + frames * len);
        stream.credits -= 128000;
        frames++;
    }
    if (!frames)
        return;
    packet[0] = frames;
    if (a2dp_source_stream_send_media_payload_rtp(stream.cid, stream.seid, 0, stream.timestamp,
                                                  packet, 1 + frames * len)) {
        audio_failed("Ошибка передачи");
        return;
    }
    stream.timestamp += frames * 128;
}
static void audio_tick(btstack_timer_source_t *t) {
    uint32_t now = btstack_run_loop_get_time_ms();
    uint32_t dt = now - stream.last_ms;
    stream.last_ms = now;
    stream.credits += (dt > 30 ? 30 : dt) * stream.rate;
    if (!stream.used) {
        stream.credits = stream.ticking = 0;
        return;
    }
    if (stream.credits > 128000 * 12)
        stream.credits = 128000 * 12;
    btstack_run_loop_set_timer(t, 6);
    btstack_run_loop_add_timer(t);
    if (!stream.pending && stream.credits >= 128000 * 3) {
        stream.pending = 1;
        a2dp_source_stream_endpoint_request_can_send_now(stream.cid, stream.seid);
    }
}
static void audio_started(void) {
    if (stream.live)
        return;
    struct sockaddr_un a = {.sun_family = AF_UNIX, .sun_path = "/run/bt-pcm"};
    int s = socket(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    unlink(a.sun_path);
    if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof a)) {
        if (s >= 0)
            close(s);
        audio_failed("Ошибка аудио");
        return;
    }
    btstack_run_loop_remove_timer(&stream.timeout);
    stream.fd = s;
    setup(&stream.input, s, pcm_input);
    stream.live = 1;
    stream.last_ms = btstack_run_loop_get_time_ms();
    btstack_run_loop_set_timer_handler(&stream.timer, audio_tick);

    gap_set_bondable_mode(0);
    pairing = confirm = 0;
    FILE *f = fopen("/run/phone/.bt-headset", "wb");
    if (f) {
        fwrite(target, 1, 6, f);
        fclose(f);
    }
    publish("Наушники A2DP");
}
static void audio_event(uint8_t type, uint16_t channel, uint8_t *p, uint16_t size) {
    (void)channel;
    (void)size;
    if (type != HCI_EVENT_PACKET || p[0] != HCI_EVENT_A2DP_META || !stream.cid)
        return;
    uint16_t cid = little_endian_read_16(p, 3);
    if (cid != stream.cid)
        return;
    switch (p[2]) {
    case A2DP_SUBEVENT_SIGNALING_CONNECTION_ESTABLISHED:
        if (a2dp_subevent_signaling_connection_established_get_status(p))
            audio_failed("Нет связи A2DP");
        break;
    case A2DP_SUBEVENT_SIGNALING_MEDIA_CODEC_SBC_CONFIGURATION: {
        int rate = a2dp_subevent_signaling_media_codec_sbc_configuration_get_sampling_frequency(p);
        int pool = a2dp_subevent_signaling_media_codec_sbc_configuration_get_max_bitpool_value(p);
        int channel_mode =
            a2dp_subevent_signaling_media_codec_sbc_configuration_get_channel_mode(p);
        int mode = channel_mode == AVDTP_CHANNEL_MODE_JOINT_STEREO ? SBC_CHANNEL_MODE_JOINT_STEREO
                   : channel_mode == AVDTP_CHANNEL_MODE_STEREO     ? SBC_CHANNEL_MODE_STEREO
                                                                   : -1;
        stream.configured =
            a2dp_subevent_signaling_media_codec_sbc_configuration_get_block_length(p) == 16 &&
            a2dp_subevent_signaling_media_codec_sbc_configuration_get_subbands(p) == 8 &&
            a2dp_subevent_signaling_media_codec_sbc_configuration_get_allocation_method(p) == 1 &&
            configure_sbc(rate, pool, mode);
        break;
    }
    case A2DP_SUBEVENT_STREAM_ESTABLISHED:
        if (a2dp_subevent_stream_established_get_status(p) || !stream.configured ||
            a2dp_source_start_stream(cid, stream.seid))
            audio_failed("Нет потока SBC");
        break;
    case A2DP_SUBEVENT_STREAM_STARTED:
        if (stream.configured)
            audio_started();
        break;
    case A2DP_SUBEVENT_STREAMING_CAN_SEND_MEDIA_PACKET_NOW:
        send_sbc();
        break;
    case A2DP_SUBEVENT_STREAM_SUSPENDED:
    case A2DP_SUBEVENT_STREAM_RELEASED:
    case A2DP_SUBEVENT_SIGNALING_CONNECTION_RELEASED:
        if (p[2] == A2DP_SUBEVENT_SIGNALING_CONNECTION_RELEASED)
            stream.cid = 0;
        audio_failed("Наушники отключены");
        break;
    }
}
static int audio_init(void) {
    static uint8_t caps[] = {0x33, 0x15, 2, 51}, config[4], record[256];
    sdp_init();
    a2dp_source_init();
    a2dp_source_register_packet_handler(audio_event);
    avdtp_stream_endpoint_t *ep = a2dp_source_create_stream_endpoint(
        AVDTP_AUDIO, AVDTP_CODEC_SBC, caps, sizeof caps, config, sizeof config);
    if (!ep)
        return -1;
    stream.seid = avdtp_local_seid(ep);
    avdtp_set_preferred_sampling_frequency(ep, 48000);
    a2dp_source_create_sdp_record(record, sdp_create_service_record_handle(),
                                  AVDTP_SOURCE_FEATURE_MASK_PLAYER, NULL, NULL);
    return sdp_register_service(record);
}
static void audio_connect(void) {
    gap_set_bondable_mode(1);
    pairing = 1;
    publish("Подключение A2DP…");
    btstack_run_loop_set_timer_handler(&stream.timeout, audio_deadline);
    btstack_run_loop_set_timer(&stream.timeout, 45000);
    btstack_run_loop_add_timer(&stream.timeout);
    if (a2dp_source_establish_stream(target, &stream.cid))
        audio_failed("Ошибка A2DP");
}
