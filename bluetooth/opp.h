#pragma once
#include "obex.h"
#include "classic/sdp_util.h"
#include "classic/rfcomm.h"
#include "classic/sdp_client_rfcomm.h"

enum {
    OP_FIND = 1,
    OP_CONNECT,
    OP_META,
    OP_DATA,
    OP_FINAL,
    OP_HELLO,
    OP_READY,
    OP_OFFER,
    OP_SAVE,
    OP_DONE
};
static struct {
    int state, out, channel, mtu, used, queued, offset, lastpct, has_id;
    uint16_t cid;
    bd_addr_t peer;
    uint32_t size, sent, id;
    char name[240];
    uint8_t rx[OPP_PACKET], tx[OPP_PACKET];
} op = {.out = -1};
static struct inbox incoming = {.fd = -1, .dir = -1};
static btstack_timer_source_t op_timer;
static void op_event(uint8_t, uint16_t, uint8_t *, uint16_t);
static int known(bd_addr_t a) {
    link_key_t key;
    link_key_type_t type;
    return gap_get_link_key_for_bd_addr(a, key, &type);
}
static void op_finish(const char *msg) {
    btstack_run_loop_remove_timer(&op_timer);
    if (op.out >= 0)
        close(op.out);
    inbox_close(&incoming);
    uint16_t cid = op.cid;
    memset(&op, 0, sizeof op);
    op.out = -1;
    if (cid)
        rfcomm_disconnect(cid);
    publish(msg);
}
static void op_timeout(btstack_timer_source_t *t) {
    (void)t;
    op_finish(op.state == OP_DONE ? NULL : "Время истекло");
}
static void op_touch(void) {
    btstack_run_loop_remove_timer(&op_timer);
    btstack_run_loop_set_timer_handler(&op_timer, op_timeout);
    btstack_run_loop_set_timer(&op_timer, op.state == OP_DONE ? 2000 : 45000);
    btstack_run_loop_add_timer(&op_timer);
}
static void op_queue(int code, int n) {
    op.tx[0] = code;
    obput(op.tx + 1, n);
    op.queued = n;
    op.offset = 0;
    op_touch();
    if (rfcomm_request_can_send_now_event(op.cid))
        op_finish("Ошибка передачи");
}
static void op_progress(uint32_t done) {
    int pct = op.size ? (int)(100ULL * done / op.size) : 100;
    if (pct == op.lastpct)
        return;
    op.lastpct = pct;
    char msg[72];
    snprintf(msg, sizeof msg, "%s  %d%%", op.out < 0 ? "Приём" : "Отправка", pct);
    publish(msg);
}
static int op_id(void) {
    if (!op.has_id)
        return 3;
    op.tx[3] = 0xcb;
    ob32(op.tx + 4, op.id);
    return 8;
}
static void op_client(void) {
    int code = op.rx[0];
    if (op.state == OP_CONNECT) {
        struct obex_headers h;
        if (code != 0xa0 || op.used < 7 || ob16(op.rx + 5) < 255 ||
            !ob_headers(op.rx + 7, op.used - 7, &h))
            goto fail;
        op.has_id = h.has_id;
        op.id = h.connection;
        if (ob16(op.rx + 5) < (unsigned)op.mtu)
            op.mtu = ob16(op.rx + 5);
        int start = op_id();
        int n = ob_metadata(op.tx + start, op.mtu - start, op.name, op.size);
        if (n < 0)
            goto fail;
        op.state = OP_META;
        op_queue(2, start + n);
        return;
    }
    if (op.state == OP_FINAL && code == 0xa0) {
        op.state = OP_DONE;
        publish("Файл отправлен");
        op_queue(0x81, op_id());
        return;
    }
    if (op.state == OP_DONE) {
        op_finish(NULL);
        return;
    }
    if (code != 0x90)
        goto fail;
    int start = op_id();
    int n = op.mtu - start - 3;
    if (n > (int)(op.size - op.sent))
        n = op.size - op.sent;
    if (n < 0 || read(op.out, op.tx + start + 3, n) != n)
        goto fail;
    op.sent += n;
    int last = op.sent == op.size;
    op.tx[start] = last ? 0x49 : 0x48;
    obput(op.tx + start + 1, n + 3);
    op.state = last ? OP_FINAL : OP_DATA;
    op_progress(op.sent);
    op_queue(last ? 0x82 : 2, start + n + 3);
    return;
fail:
    op_finish("Отправка не удалась");
}
static void op_reject(const char *why) {
    inbox_close(&incoming);
    op.state = OP_DONE;
    publish(why);
    op_queue(0xc3, 3);
}
static void op_server(void) {
    int code = op.rx[0];
    if (code == 0x80 && op.state == OP_HELLO && op.used >= 7 && ob16(op.rx + 5) >= 255) {
        op.tx[3] = 0x10;
        op.tx[4] = 0;
        obput(op.tx + 5, OPP_PACKET);
        op.state = OP_READY;
        op_queue(0xa0, 7);
        return;
    }
    if (code == 0x81 || code == 0xff) {
        if (op.state != OP_DONE)
            publish("Передача отменена");
        inbox_close(&incoming);
        op.state = OP_DONE;
        op_queue(0xa0, 3);
        return;
    }
    struct obex_headers h;
    if ((code != 2 && code != 0x82) || (op.state != OP_READY && op.state != OP_SAVE) ||
        !ob_headers(op.rx + 3, op.used - 3, &h))
        goto fail;
    if (op.state == OP_READY) {
        if (!h.has_size || !*h.name || h.bytes > h.length)
            goto fail;
        op.size = h.length;
        strcpy(op.name, h.name);
        op.state = OP_OFFER;
        op_touch();
        publish("Принять файл?");
        return;
    }
    if ((*h.name && strcmp(h.name, op.name)) || (h.has_size && h.length != op.size))
        goto fail;
    int last = code == 0x82;
    if (!inbox_write(&incoming, h.body, h.bytes, last))
        goto fail;
    if (last) {
        op.state = OP_DONE;
        publish("Принято в E:/Bluetooth");
    } else
        op_progress(incoming.done);
    op_queue(last ? 0xa0 : 0x90, 3);
    return;
fail:
    op_reject("Ошибка приёма");
}
static void op_accept_to(int yes, const char *directory) {
    if (op.state != OP_OFFER)
        return;
    if (!yes)
        op_reject("Файл отклонён");
    else if (!directory || !inbox_begin(&incoming, directory, op.name, op.size))
        op_reject("Проверьте память E");
    else {
        op.state = OP_SAVE;
        op_server();
    }
    op.used = 0;
}
static void op_event(uint8_t type, uint16_t channel, uint8_t *p, uint16_t n) {
    if (type == RFCOMM_DATA_PACKET) {
        if (!op.cid || channel != op.cid)
            return;
        if (op.state == OP_OFFER || op.queued || op.used + n > OPP_PACKET)
            goto fail;
        memcpy(op.rx + op.used, p, n);
        op.used += n;
        if (op.used < 3)
            return;
        unsigned len = ob16(op.rx + 1);
        if (len > OPP_PACKET || len < (unsigned)op.used)
            goto fail;
        if (len > (unsigned)op.used)
            return;
        if (op.out < 0)
            op_server();
        else
            op_client();
        if (op.state != OP_OFFER)
            op.used = 0;
        return;
    }
    if (type != HCI_EVENT_PACKET)
        return;
    switch (p[0]) {
    case RFCOMM_EVENT_INCOMING_CONNECTION: {
        uint16_t cid = rfcomm_event_incoming_connection_get_rfcomm_cid(p);
        bd_addr_t a;
        rfcomm_event_incoming_connection_get_bd_addr(p, a);
        if (!visible || op.state || stream.cid || pairing || searching || !known(a)) {
            rfcomm_decline_connection(cid);
            return;
        }
        memcpy(op.peer, a, 6);
        op.cid = cid;
        op.state = OP_HELLO;
        op_touch();
        publish("Входящее соединение");
        if (rfcomm_accept_connection(cid))
            goto fail;
        break;
    }
    case RFCOMM_EVENT_CHANNEL_OPENED: {
        if (!op.state || rfcomm_event_channel_opened_get_rfcomm_cid(p) != op.cid)
            return;
        if (rfcomm_event_channel_opened_get_status(p)) {
            op.cid = 0;
            goto fail;
        }
        if (gap_security_level(rfcomm_event_channel_opened_get_con_handle(p)) < LEVEL_2)
            goto fail;
        op.mtu = rfcomm_event_channel_opened_get_max_frame_size(p);
        if (op.mtu > OPP_PACKET)
            op.mtu = OPP_PACKET;
        if (op.mtu < 64)
            goto fail;
        if (op.state == OP_CONNECT) {
            op.tx[3] = 0x10;
            op.tx[4] = 0;
            obput(op.tx + 5, OPP_PACKET);
            op_queue(0x80, 7);
        }
        break;
    }
    case RFCOMM_EVENT_CAN_SEND_NOW: {
        if (rfcomm_event_can_send_now_get_rfcomm_cid(p) != op.cid || !op.queued)
            return;
        int len = op.queued - op.offset;
        if (len > op.mtu)
            len = op.mtu;
        if (rfcomm_send(op.cid, op.tx + op.offset, len))
            goto fail;
        op.offset += len;
        if (op.offset == op.queued)
            op.queued = 0;
        else if (rfcomm_request_can_send_now_event(op.cid))
            goto fail;
        break;
    }
    case RFCOMM_EVENT_CHANNEL_CLOSED:
        if (rfcomm_event_channel_closed_get_rfcomm_cid(p) == op.cid) {
            op.cid = 0;
            op_finish(op.state == OP_DONE ? NULL : "Соединение прервано");
            publish(NULL);
        }
        break;
    }
    return;
fail:
    op_finish("Ошибка Bluetooth");
}
static void op_service(uint8_t type, uint16_t channel, uint8_t *p, uint16_t n) {
    (void)channel;
    (void)n;
    if (type != HCI_EVENT_PACKET || op.state != OP_FIND)
        return;
    if (p[0] == SDP_EVENT_QUERY_RFCOMM_SERVICE)
        op.channel = sdp_event_query_rfcomm_service_get_rfcomm_channel(p);
    if (p[0] == SDP_EVENT_QUERY_COMPLETE) {
        op.state = OP_CONNECT;
        if (!op.channel || rfcomm_create_channel(op_event, op.peer, op.channel, &op.cid))
            op_finish("Нет службы OPP");
    }
}
static void op_send(int i) {
    if (!known(found[i])) {
        publish("Сначала сопряжение");
        return;
    }
    char path[1100];
    FILE *f = fopen("/run/bt-outbox", "r");
    if (!f) {
        publish("Выберите файл");
        return;
    }
    int ok = fgets(path, sizeof path, f) != NULL;
    fclose(f);
    unlink("/run/bt-outbox");
    if (!ok || strpbrk(path, "\r\n"))
        goto fail;
    const char *roots[] = {"/run/internal/", "/run/card/", "/run/phone/"};
    int dir = -1;
    char *s = NULL;
    for (int j = 0; j < 3; j++) {
        size_t len = strlen(roots[j]);
        if (!strncmp(path, roots[j], len)) {
            dir = open(roots[j], O_DIRECTORY | O_RDONLY | O_CLOEXEC);
            s = path + len;
            break;
        }
    }
    if (dir < 0)
        goto fail;
    char *part;
    while ((part = strsep(&s, "/")) != NULL) {
        if (!ob_name(part) || !strcmp(part, "data") || !strcmp(part, "JavaData")) {
            close(dir);
            goto fail;
        }
        int next = openat(dir, part,
                          O_NOFOLLOW | O_RDONLY | O_NONBLOCK | O_CLOEXEC | (s ? O_DIRECTORY : 0));
        close(dir);
        dir = next;
        if (dir < 0)
            goto fail;
        if (!s) {
            strcpy(op.name, part);
            break;
        }
    }
    struct stat st;
    if (fstat(dir, &st) || !S_ISREG(st.st_mode) || st.st_size < 0 || st.st_size > OPP_MAX) {
        close(dir);
        goto fail;
    }
    op.out = dir;
    op.size = st.st_size;
    op.state = OP_FIND;
    memcpy(op.peer, found[i], 6);
    publish("Поиск службы OPP");
    op_touch();
    if (sdp_client_query_rfcomm_channel_and_name_for_service_class_uuid(op_service, op.peer,
                                                                        0x1105))
        op_finish("Bluetooth занят");
    return;
fail:
    publish("Файл недоступен");
}
#define OPP_CHANNEL 9
static int op_init(void) {
    static uint8_t record[200];
    rfcomm_init();
    rfcomm_set_required_security_level(LEVEL_2);
    if (rfcomm_register_service(op_event, OPP_CHANNEL, 1000))
        return 1;
    de_create_sequence(record);
#define ATTR(x) de_add_number(record, DE_UINT, DE_SIZE_16, x)
#define UUID(seq, x) de_add_number(seq, DE_UUID, DE_SIZE_16, x)
    ATTR(0);
    de_add_number(record, DE_UINT, DE_SIZE_32, sdp_create_service_record_handle());
    ATTR(1);
    uint8_t *a = de_push_sequence(record);
    UUID(a, 0x1105);
    de_pop_sequence(record, a);
    ATTR(4);
    a = de_push_sequence(record);
    uint8_t *b = de_push_sequence(a);
    UUID(b, 0x100);
    de_pop_sequence(a, b);
    b = de_push_sequence(a);
    UUID(b, 3);
    de_add_number(b, DE_UINT, DE_SIZE_8, OPP_CHANNEL);
    de_pop_sequence(a, b);
    b = de_push_sequence(a);
    UUID(b, 8);
    de_pop_sequence(a, b);
    de_pop_sequence(record, a);
    ATTR(5);
    a = de_push_sequence(record);
    UUID(a, 0x1002);
    de_pop_sequence(record, a);
    ATTR(9);
    a = de_push_sequence(record);
    b = de_push_sequence(a);
    UUID(b, 0x1105);
    de_add_number(b, DE_UINT, DE_SIZE_16, 0x0100);
    de_pop_sequence(a, b);
    de_pop_sequence(record, a);
    ATTR(0x100);
    de_add_data(record, DE_STRING, 11, (uint8_t *)"Object Push");
    ATTR(0x303);
    a = de_push_sequence(record);
    de_add_number(a, DE_UINT, DE_SIZE_8, 0xff);
    de_pop_sequence(record, a);
#undef UUID
#undef ATTR
    return sdp_register_service(record);
}
