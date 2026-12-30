// Feed both ends of a PUT through the actual OBEX handlers without a radio.
#include "btstack_event.h"
#include "classic/rfcomm.h"
#include "classic/sdp_client_rfcomm.h"
#include "classic/sdp_server.h"
#include "gap.h"
#include "hci.h"
#include <assert.h>
#include <stdlib.h>
static bd_addr_t found[20];
static int visible, pairing, searching;
static struct {
    int cid;
} stream;
static void publish(const char *msg) { (void)msg; }
#define btstack_run_loop_remove_timer(t) ((void)0)
#define btstack_run_loop_set_timer_handler(t, cb) ((void)0)
#define btstack_run_loop_set_timer(t, x) ((void)0)
#define btstack_run_loop_add_timer(t) ((void)0)
#define rfcomm_request_can_send_now_event(cid) 0
#define rfcomm_disconnect(cid) ((void)0)
#define rfcomm_send(cid, p, n) 0
#define rfcomm_accept_connection(cid) 0
#define rfcomm_decline_connection(cid) ((void)0)
#define gap_security_level(h) LEVEL_2
#define gap_get_link_key_for_bd_addr(a, k, t) 1
#include "opp.h"
static void deliver(const uint8_t *p, int n) {
    uint8_t buf[OPP_PACKET];
    assert(n <= OPP_PACKET);
    memcpy(buf, p, n);
    op.queued = 0;
    for (int i = 0; i < n; i += 11)
        op_event(RFCOMM_DATA_PACKET, 1, buf + i, n - i > 11 ? 11 : n - i);
}
int main(void) {
    char dir[96];
    const char *root = !access("/run/internal-ready", F_OK) ? "/run/internal" :
                       !access("/etc/ct07-buildroot", F_OK) ? "/run" : "/tmp";
    snprintf(dir, sizeof dir, "%s/ct07-opp.XXXXXX", root);
    assert(mkdtemp(dir) && !chdir(dir));
    const char *name = "Проверка 07.txt";
    const uint8_t success[] = {0xa0, 0, 7, 0x10, 0, 4, 0}, more[] = {0x90, 0, 3},
                  ok[] = {0xa0, 0, 3};
    uint8_t payload[8000], copy[sizeof payload];
    for (size_t i = 0; i < sizeof payload; i++)
        payload[i] = i % 199;
    int file = open("source", O_CREAT | O_EXCL | O_RDWR, 0600);
    assert(file >= 0 && write(file, payload, sizeof payload) == sizeof payload &&
           lseek(file, 0, SEEK_SET) == 0);
    op.out = file;
    op.cid = 1;
    op.state = OP_CONNECT;
    op.mtu = 400;
    op.size = sizeof payload;
    strcpy(op.name, name);
    deliver(success, sizeof success);
    assert(op.state == OP_META && op.tx[0] == 2);
    __typeof__(op) client = op;
    op = (__typeof__(op)){.out = -1, .state = OP_READY, .cid = 1};
    deliver(client.tx, client.queued);
    assert(op.state == OP_OFFER && incoming.fd < 0 && !strcmp(op.name, name));
    op_accept_to(0, ".");
    assert(op.tx[0] == 0xc3 && access(name, F_OK));
    op = (__typeof__(op)){.out = -1, .state = OP_READY, .cid = 1};
    deliver(client.tx, client.queued);
    assert(op.state == OP_OFFER);
    op_accept_to(1, ".");
    assert(op.state == OP_SAVE);
    __typeof__(op) server = op;
    while (client.state != OP_FINAL) {
        op = client;
        deliver(more, sizeof more);
        client = op;
        op = server;
        deliver(client.tx, client.queued);
        server = op;
        assert(server.tx[0] == (client.state == OP_FINAL ? 0xa0 : 0x90));
    }
    assert(op.state == OP_READY && op.completed == 1 && op_idle());
    op = client;
    deliver(ok, sizeof ok);
    assert(op.state == OP_DONE && op.tx[0] == 0x81);
    op_finish(NULL);
    assert(inbox_begin(&incoming, ".", name, 2) && inbox_write(&incoming, "XX", 2, 1));
    int f = open(name, O_RDONLY);
    assert(f >= 0 && read(f, copy, sizeof copy) == sizeof copy &&
           !memcmp(payload, copy, sizeof copy));
    close(f);
    // Three PUTs on one channel. Approve only the first, then the rest of the session.
    assert(!mkdir("in", 0700));
    op_roots[0] = "./";
    FILE *batch = tmpfile();
    assert(batch && fputs("./source\n./source\n./source\n", batch) >= 0);
    assert(op_batch(batch) && op.total == 3);
    op.cid = 1;
    op.state = OP_CONNECT;
    op.mtu = 400;
    deliver(success, sizeof success);
    client = op;
    server = (__typeof__(op)){.out = -1, .state = OP_READY, .cid = 1};
    for (int i = 0; i < 3; i++) {
        assert(client.state == OP_META && client.completed == i && client.sent == 0);
        op = server;
        deliver(client.tx, client.queued);
        if (i < 2) {
            assert(op.state == OP_OFFER && incoming.fd < 0);
            op_accept_to(i == 0 ? 1 : 2, "in");
        }
        assert(op.state == OP_SAVE);
        server = op;
        while (client.state != OP_FINAL) {
            op = client;
            deliver(server.tx, server.queued);
            client = op;
            op = server;
            deliver(client.tx, client.queued);
            server = op;
        }
        assert(server.state == OP_READY && server.completed == i + 1 && server.tx[0] == 0xa0);
        op = client;
        deliver(server.tx, server.queued);
        client = op;
        char dst[64];
        if (i)
            snprintf(dst, sizeof dst, "in/%d-source", i);
        else
            strcpy(dst, "in/source");
        f = open(dst, O_RDONLY);
        assert(f >= 0 && read(f, copy, sizeof copy) == sizeof copy &&
               !memcmp(copy, payload, sizeof copy));
        close(f);
    }
    assert(client.state == OP_DONE && client.tx[0] == 0x81 && client.completed == 3);
    op = server;
    deliver(client.tx, client.queued);
    assert(op.state == OP_DONE && op.tx[0] == 0xa0);
    op_finish(NULL);
    assert(!op.accept_dir);
    op = client;
    deliver(ok, sizeof ok);
    assert(!op.state && !op.list && op.out == -1);
    assert(!unlink("in/source") && !unlink("in/1-source") && !unlink("in/2-source"));
    assert(!rmdir("in"));
    // A selected file disappearing midway must not resend its predecessor.
    batch = tmpfile();
    assert(batch && fputs("./source\n./gone\n", batch) >= 0 && op_batch(batch));
    op.state = OP_FINAL;
    op.cid = 1;
    deliver(ok, sizeof ok);
    assert(!op.state && op.out == -1 && !op.list);
    puts("OPP multi-file send/receive, per-file approval, accept-all and missing file OK");
    assert(!ob_name("../escape") && !ob_name(".hidden") && !ob_name("a/b") && !ob_name("a\\b"));
    struct obex_headers h;
    uint8_t bad[] = {1, 0, 1};
    assert(!ob_headers(bad, sizeof bad, &h));
    assert(inbox_begin(&incoming, ".", "partial", 4));
    assert(!inbox_write(&incoming, "XX", 2, 1));
    inbox_close(&incoming);
    assert(access("partial", F_OK));
    unlink(name);
    unlink("1-Проверка 07.txt");
    unlink("source");
    assert(!chdir("/") && !rmdir(dir));
    puts("OPP UTF-16 names, rejection, fragmented PUT, exact bytes, duplicates and early close OK");
}
