#pragma once
// Called outside the AT parser. Do not retry an ambiguous reply since CNMA
// has no message ID and could acknowledge a later delivery.
static int confirm_delivery(int fd) {
    if (!ack_count)
        return 0;
    struct delivery_ack a = pending[first_ack];
    first_ack = (first_ack + 1) % (sizeof pending / sizeof pending[0]);
    ack_count--;
    char cmd[64], response[1024];
    snprintf(cmd, sizeof cmd, "AT+%sCNMA=%s\r", a.ims ? "EIMS" : "",
             a.stored ? "1, 2, \"0000\"" : "2, 3, \"00D300\"");
    int rc = at(fd, cmd, response, sizeof response, 2200);
    int code = 0;
    const char *p = strstr(response, "+CMS ERROR:");
    if (!p)
        p = strstr(response, "+CME ERROR:");
    if (p)
        sscanf(p + 11, "%6d", &code);
    fprintf(stderr, "SMS receive storage=%d ack=%d error=%d\n", a.stored, rc, code);
    return rc;
}
