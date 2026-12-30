// The CT07 STP character device already carries H4. No tty line discipline.
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <sys/stat.h>
#include <string.h>
#include "hci.h"
#include "gap.h"
#include "btstack_memory.h"
#include "btstack_event.h"
#include "l2cap.h"
#include <stdlib.h>
#include "btstack_run_loop_posix.h"
#include "btstack_tlv_posix.h"
#include "classic/btstack_link_key_db_tlv.h"
static int fd = -1, ipc;
static btstack_data_source_t hc, keys;
static void (*receive)(uint8_t, uint8_t *, uint16_t);
static void input(btstack_data_source_t *src, btstack_data_source_callback_type_t type) {
    (void)src;
    (void)type;
    static uint8_t buf[4096];
    static size_t used;
    ssize_t n = read(fd, buf + used, sizeof buf - used);
    if (n < 0 && errno == EAGAIN)
        return;
    if (n <= 0)
        exit(6);
    used += n;
    while (used >= 3) {
        int tag = buf[0];
        size_t size;
        if (tag == 4)
            size = 3 + buf[2];
        else if (tag == 2) {
            if (used < 5)
                return;
            size = 5 + buf[3] + 256 * buf[4];
        } else if (tag == 3) {
            if (used < 4)
                return;
            size = 4 + buf[3];
        } else {
            memmove(buf, buf + 1, --used);
            continue;
        }
        if (size > 1800)
            exit(7);
        if (used < size)
            return;
        uint8_t data[1820];
        memcpy(data + 16, buf + 1, size - 1);
        receive(tag, data + 16, size - 1);
        used -= size;
        memmove(buf, buf + size, used);
    }
}
static void setup(btstack_data_source_t *s, int dev,
                  void (*cb)(btstack_data_source_t *, btstack_data_source_callback_type_t)) {
    btstack_run_loop_set_data_source_fd(s, dev);
    btstack_run_loop_set_data_source_handler(s, cb);
    btstack_run_loop_enable_data_source_callbacks(s, DATA_SOURCE_CALLBACK_READ);
    btstack_run_loop_add_data_source(s);
}
static int start(void) {
    fd = open("/dev/stpbt", O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0)
        return -1;
    setup(&hc, fd, input);
    return 0;
}
static int stop(void) {
    btstack_run_loop_remove_data_source(&hc);
    close(fd);
    fd = -1;
    return 0;
}
static void reg(void (*h)(uint8_t, uint8_t *, uint16_t)) { receive = h; }
static int output(uint8_t type, uint8_t *p, int n) {
    uint8_t b[2048];
    if (n < 0 || n > 2047)
        return -1;
    b[0] = type;
    memcpy(b + 1, p, n);
    return write(fd, b, n + 1) == n + 1 ? 0 : -1;
}
static void init(const void *c) { (void)c; }
static const hci_transport_t transport = {.name = "CT07",
                                          .init = init,
                                          .open = start,
                                          .close = stop,
                                          .register_packet_handler = reg,
                                          .send_packet = output};
static bd_addr_t found[20], target;
static char labels[20][96], status[96];
static int count, pairing, confirm, ready, searching, visible;
static btstack_timer_source_t timer;
static btstack_tlv_posix_t tlv;
static void publish(const char *msg);
#include "stream.h"
#include "opp.h"
static int inbound;
static void remember_peers(void) {
    btstack_link_key_iterator_t it;
    bd_addr_t peer;
    link_key_t key;
    link_key_type_t type;
    if (!gap_link_key_iterator_init(&it))
        return;
    while (count < 20 && gap_link_key_iterator_get_next(&it, peer, key, &type)) {
        int i = 0;
        while (i < count && memcmp(found[i], peer, 6))
            i++;
        if (i == count) {
            memcpy(found[count], peer, 6);
            snprintf(labels[count++], 96, "%s", bd_addr_to_str(peer));
        }
    }
    gap_link_key_iterator_done(&it);
}
static void publish(const char *msg) {
    if (msg)
        snprintf(status, sizeof status, "%s", msg);
    FILE *f = fopen("/run/bt.new", "w");
    if (!f)
        return;
    fprintf(f, "%d %d %d %d %d %d %d %u\n%s\n%s\n%s\n", ready, searching, pairing, confirm, visible,
            stream.live, op.state == OP_OFFER ? 2 : op.state && !op_idle() ? 1 : 0,
            op.size, status, op.name, bd_addr_to_str(op.state ? op.peer : target));
    for (int i = 0; i < count; i++)
        fprintf(f, "%d%s\n", known(found[i]), labels[i]);
    fclose(f);
    rename("/run/bt.new", "/run/bt");
}
static void hide(btstack_timer_source_t *t) {
    (void)t;
    visible = 0;
    if (!pairing)
        gap_set_bondable_mode(0);
    gap_discoverable_control(0);
    gap_connectable_control(0);
    publish(NULL);
}
static void handle(uint8_t t, uint16_t ch, uint8_t *p, uint16_t n) {
    (void)n;
    (void)ch;
    if (t != HCI_EVENT_PACKET)
        return;
    bd_addr_t a;
    char b[80];
    switch (hci_event_packet_get_type(p)) {
    case BTSTACK_EVENT_STATE:
        if (btstack_event_state_get_state(p) == HCI_STATE_WORKING) {
            ready = 1;
            alarm(0);
            const btstack_tlv_t *impl =
                btstack_tlv_posix_init_instance(&tlv, "/run/phone/.bt-keys");
            hci_set_link_key_db(btstack_link_key_db_tlv_get_instance(impl, &tlv));
            remember_peers();
            publish("Включён");
        } else if (btstack_event_state_get_state(p) == HCI_STATE_OFF) {
            unlink("/run/bt");
            exit(0);
        }
        break;
    case GAP_EVENT_INQUIRY_RESULT:
        gap_event_inquiry_result_get_bd_addr(p, a);
        int i = 0;
        while (i < count && memcmp(found[i], a, 6))
            i++;
        if (i >= 20)
            break;
        if (i == count) {
            count++;
            memcpy(found[i], a, 6);
            snprintf(labels[i], 96, "%s", bd_addr_to_str(a));
        }
        if (gap_event_inquiry_result_get_name_available(p)) {
            int l = gap_event_inquiry_result_get_name_len(p);
            if (l > 94)
                l = 94;
            if (l > 0) {
                memcpy(labels[i], gap_event_inquiry_result_get_name(p), l);
                labels[i][l] = 0;
                for (int j = 0; j < l; j++)
                    if ((unsigned char)labels[i][j] < 32)
                        labels[i][j] = ' ';
            }
        }
        publish(NULL);
        break;
    case GAP_EVENT_INQUIRY_COMPLETE:
        searching = 0;
        remember_peers();
        publish(count ? "Выбери устройство" : "Ничего не найдено");
        break;
    case HCI_EVENT_USER_CONFIRMATION_REQUEST:
        hci_event_user_confirmation_request_get_bd_addr(p, a);
        if (!pairing && visible && !op.state && !stream.cid && !searching) {
            memcpy(target, a, 6);
            inbound = pairing = 1;
        }
        if (!pairing || memcmp(target, a, 6)) {
            gap_ssp_confirmation_negative(a);
            break;
        }
        confirm = 1;
        snprintf(b, sizeof b, "Код %06u",
                 (unsigned)hci_event_user_confirmation_request_get_numeric_value(p));
        publish(b);
        break;
    case HCI_EVENT_USER_PASSKEY_NOTIFICATION:
        snprintf(b, sizeof b, "Код %06u",
                 (unsigned)hci_event_user_passkey_notification_get_numeric_value(p));
        publish(b);
        break;
    case HCI_EVENT_SIMPLE_PAIRING_COMPLETE:
        hci_event_simple_pairing_complete_get_bd_addr(p, a);
        if (inbound && !memcmp(target, a, 6)) {
            inbound = pairing = confirm = 0;
            gap_set_bondable_mode(visible);
            if (!hci_event_simple_pairing_complete_get_status(p)) {
                int i = 0;
                while (i < count && memcmp(found[i], a, 6))
                    i++;
                if (i == count && count < 20) {
                    memcpy(found[count], a, 6);
                    snprintf(labels[count++], 96, "%s", bd_addr_to_str(a));
                }
                publish("Сопряжено");
            } else
                publish("Нет сопряжения");
        }
        break;
    case HCI_EVENT_LINK_KEY_NOTIFICATION:
        remember_peers();
        publish(NULL);
        break;
    case HCI_EVENT_PIN_CODE_REQUEST:
        hci_event_pin_code_request_get_bd_addr(p, a);
        gap_pin_code_negative(a);
        publish("Нужен старый PIN");
        break;
    case GAP_EVENT_DEDICATED_BONDING_COMPLETED:
        gap_set_bondable_mode(0);
        pairing = confirm = 0;
        publish(gap_event_dedicated_bonding_completed_get_status(p) ? "Нет сопряжения"
                                                                    : "Сопряжено");
        break;
    }
}
static void key(btstack_data_source_t *src, btstack_data_source_callback_type_t type) {
    (void)src;
    (void)type;
    unsigned char k;
    if (read(ipc, &k, 1) != 1)
        return;
    if (k == 'q') {
        if (op.state)
            op_finish(NULL);
        stop_audio();
        unlink("/run/bt");
        alarm(4);
        hci_power_control(HCI_POWER_OFF);
        return;
    }
    if (!ready)
        return;
    if (confirm && (k == 'y' || k == 'n')) {
        if (k == 'y')
            gap_ssp_confirmation_response(target);
        else
            gap_ssp_confirmation_negative(target);
        confirm = 0;
        publish(k == 'y' ? "Подтверждение…" : "Отмена");
        return;
    }
    if (op_idle() && k != 'Y' && k != 'N' && k != 'M' && k != 'X')
        op_finish(NULL);
    if (op.state) {
        if (op.state == OP_OFFER && (k == 'Y' || k == 'N' || k == 'M'))
            op_accept_to(k == 'M' ? 2 : k == 'Y',
                         access("/run/internal-ready", F_OK) ? NULL : "/run/internal/Bluetooth");
        else if (k == 'X')
            op_finish("Отменено");
        return;
    }
    if (k == 'x' && stream.cid) {
        audio_failed("Наушники отключены");
        return;
    }
    if (stream.cid)
        return;
    if (pairing || searching)
        return;
    if (k >= 160 && k < 160 + count) {
        op_send(k - 160);
        return;
    }
    if (k == 'v') {
        if (visible) {
            btstack_run_loop_remove_timer(&timer);
            hide(&timer);
        } else {
            visible = 1;
            gap_set_bondable_mode(1);
            gap_connectable_control(1);
            gap_discoverable_control(1);
            btstack_run_loop_set_timer_handler(&timer, hide);
            btstack_run_loop_set_timer(&timer, 60000);
            btstack_run_loop_add_timer(&timer);
        }
        publish(NULL);
        return;
    }
    if (k == 'z') {
        FILE *f = fopen("/run/phone/.bt-headset", "rb");
        int ok = f && fread(target, 1, 6, f) == 6;
        if (f)
            fclose(f);
        if (ok)
            audio_connect();
        else
            publish("Сначала выполни поиск");
        return;
    }
    if (k >= 'A' && k < 'A' + count) {
        memcpy(target, found[k - 'A'], 6);
        if (visible) {
            btstack_run_loop_remove_timer(&timer);
            hide(&timer);
        }
        audio_connect();
        return;
    }
    if (k == 's') {
        count = 0;
        searching = 1;
        publish("Идёт поиск…");
        if (gap_inquiry_start(6)) {
            searching = 0;
            publish("Ошибка поиска");
        }
    } else if (k >= 128 && k < 128 + count) {
        if (visible) {
            btstack_run_loop_remove_timer(&timer);
            hide(&timer);
        }
        gap_set_bondable_mode(1);
        memcpy(target, found[k - 128], 6);
        pairing = 1;
        publish("Сопряжение…");
        if (gap_dedicated_bonding(target, 0)) {
            gap_set_bondable_mode(0);
            pairing = 0;
            publish("Ошибка соединения");
        }
    }
}
int main(int argc, char **argv) {
    if (argc == 3 && !strcmp(argv[1], "--check-sbc")) {
        int rate = atoi(argv[2]);
        if (!configure_sbc(rate, 51, SBC_CHANNEL_MODE_JOINT_STEREO))
            return 1;
        int16_t samples[960];
        uint8_t out[256];
        while (fread(samples, sizeof samples, 1, stdin)) {
            queue_pcm(samples, 480);
            while (stream.used >= (rate == 48000 ? 128u : 140u)) {
                encode_frame(out);
                fwrite(out, stream.sbc->sbc_buffer_length(&stream.encoder), 1, stdout);
            }
        }
        return 0;
    }
    if (access("/etc/ct07-buildroot", F_OK))
        return 1;
    umask(077);
    alarm(16);
    unlink("/run/bt-pcm");
    unlink("/run/bt-key");
    if (mkfifo("/run/bt-key", 0600) || (ipc = open("/run/bt-key", O_RDWR | O_NONBLOCK)) < 0)
        return 2;
    publish("Запуск…");
    btstack_memory_init();
    btstack_run_loop_init(btstack_run_loop_posix_get_instance());
    hci_init(&transport, NULL);
    l2cap_init();
    if (audio_init() || op_init())
        return 8;
    static btstack_packet_callback_registration_t cb;
    cb.callback = handle;
    hci_add_event_handler(&cb);
    gap_set_local_name("Ctyon CT07");
    gap_set_class_of_device(0x180204);
    gap_ssp_set_io_capability(SSP_IO_CAPABILITY_DISPLAY_YES_NO);
    gap_ssp_set_auto_accept(0);
    gap_set_bondable_mode(0);
    gap_connectable_control(0);
    gap_discoverable_control(0);
    hci_set_inquiry_mode(INQUIRY_MODE_RSSI_AND_EIR);
    setup(&keys, ipc, key);
    if (hci_power_control(HCI_POWER_ON))
        return 3;
    btstack_run_loop_execute();
    return 0;
}
