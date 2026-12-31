#include "../modem/identity.h"

static struct identity device_id;
static int id_fd = -1;
static int64_t id_deadline;
static void clear_identity(void) {
    if (id_fd >= 0)
        close(id_fd);
    id_fd = -1;
    explicit_bzero(&device_id, sizeof device_id);
}
static void open_identity(void) {
    clear_identity();
    id_deadline = tick + 6000;
    id_fd = operation_socket('I', NULL, 0);
}
static int read_identity(void) {
    if (id_fd < 0)
        return 0;
    ssize_t n = recv(id_fd, &device_id, sizeof device_id, MSG_TRUNC | MSG_DONTWAIT);
    if (n < 0 && (errno == EAGAIN || errno == EINTR) && tick < id_deadline)
        return 0;
    close(id_fd);
    id_fd = -1;
    for (int i = 0; i < 2; i++)
        if (n != sizeof device_id || !valid_imei(device_id.imei[i]))
            memset(device_id.imei[i], 0, sizeof device_id.imei[i]);
    return 1;
}
static void identity_screen(void) {
    header("IMEI", 0);
    selection(5, 65, 230, 185, 0);
    for (int i = 0; i < 2; i++) {
        center(120, 99 + i * 83, 1, INK, i ? "IMEI 2" : "IMEI 1");
        const char *s = *device_id.imei[i] ? device_id.imei[i]
                      : id_fd >= 0 ? tr("Чтение…") : tr("Недоступен");
        center(120, 130 + i * 83, width(2, s) > 213 ? 1 : 2, INK, s);
    }
    soft("", tr("ОК"), tr("Назад"));
}

static void identity_key(char k) {
    int ok = k == 'o' || k == 'g';
    if (ok || k == 'r' || k == 'e') {
        clear_identity();
        back();
    }
}
