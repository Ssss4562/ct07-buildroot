#define _GNU_SOURCE
#include <assert.h>
#include "ussd.h"
#include "port.h"
#define INBOX_PATH "work/mock-inbox"
#include "events.h"
#include "confirm.h"
#include "sms.h"
#define CT07_TEST_CALLS
#include "calls.h"
#include "identity.h"
#include "stk.h"
#include "../src/inbox.h"
static void multipart_test(void) {
    char dir[] = "/tmp/ct07-inbox-XXXXXX";
    int orig = open(".", O_DIRECTORY | O_RDONLY);
    assert(orig >= 0 && mkdtemp(dir) && !chdir(dir) && !mkdir("work", 0700));
    assert(!store_received("00400B912143658709F1000862219251050300080500037103020431"));
    assert(!store_received("00400B912143658709F10008622192510503000906080400710301042F"));
    assert(!store_received("00400B912143658709F1000862219251050300080500037103010410"));
    mail_list();
    assert(mailcount == 2 && inbox[0].received == 2 && inbox[1].received == 1);
    char *s = mail_body(&inbox[0]);
    assert(s && strstr(s, "Аб") == s && strstr(s, "Нет части 3 из 3"));
    free(s);
    assert(!store_received("00400B912143658709F1000862219251060300080500037103030432"));
    mail_list();
    assert(mailcount == 2 && inbox[0].received == 3 && inbox[1].received == 1);
    s = mail_body(&inbox[0]);
    assert(s && !strcmp(s, "Абв"));
    free(s);
    assert(!mail_delete(&inbox[0]) && !mail_delete(&inbox[1]));
    const int parts[] = {2, 1, 3};
    const char *fragment[] = {"сло", "во ", "целиком"};
    for (int i = 0; i < 3; i++) {
        char name[128];
        snprintf(name, sizeof name, INBOX_PATH "/00179859000%d-000000000.txt", i);
        FILE *f = fopen(name, "w");
        assert(f);
        fprintf(f, "Test\n30.12.26 01:02  (%d/3)\n%s\n", parts[i], fragment[parts[i]-1]);
        fclose(f);
    }
    mail_list();
    assert(mailcount == 1 && inbox[0].received == 3);
    s = mail_body(&inbox[0]);
    assert(s && !strcmp(s, "слово целиком"));
    free(s);
    assert(!mail_delete(&inbox[0]));
    assert(!unlink(INBOX_PATH "/.unread") && !rmdir(INBOX_PATH) && !rmdir("work"));
    assert(!fchdir(orig) && !rmdir(dir));
    close(orig);
    const char *batch = "+CMTI: \"SM\",8\r\n+CMTI: \"SM\",9\r\n+CMTI: \"SM\",8\r\n";
    events(10, batch, strlen(batch));
    assert(next_sms_slot() == 8 && next_sms_slot() == 9 && next_sms_slot() == -1);
    puts("SMS references, missing/late parts, legacy order, deletion and SIM queue OK");
}
int main(void) {
    multipart_test();
    struct toolkit t;
    assert(stk_parse("D0108103012500820281828501548F020141", &t) == 0);
    assert(t.type == 0x25 && t.n == 1 && t.id[0] == 1 && !strcmp(t.item[0], "A"));
    assert(stk_parse("D081FF8103012500", &t) < 0);
    struct incoming msg;
    const char *ru = "00000B912143658709F10008622192510503000C041F04400438043204350442";
    assert(decode_sms(ru, &msg) == 0);
    assert(!strcmp(msg.who, "+12345678901") && !strcmp(msg.body, "Привет"));
    assert(decode_sms("00000B912143658709F100006221925105030005E8329BFD06", &msg) == 0 &&
           !strcmp(msg.body, "hello"));
    assert(decode_sms("00400B912143658709F100086221925105030008050003710201042F", &msg) == 0 &&
           msg.part == 1 && msg.total == 2 && !strcmp(msg.body, "Я"));
    char bad[160];
    strcpy(bad, ru);
    for (size_t j = 0; j < strlen(ru); j++) {
        bad[j] = 0;
        assert(decode_sms(bad, &msg) < 0);
        bad[j] = ru[j];
    }
    char item[512];
    snprintf(item, sizeof item, "\r\n+CMT: ,31\r\n%s\r\n", ru);
    events(10, item, 15);
    events(10, item + 15, strlen(item) - 15);
    assert(ack_count == 1 && pending[first_ack].stored && !access(INBOX_PATH "/.unread", F_OK));
    int channel[2];
    assert(!socketpair(AF_UNIX, SOCK_SEQPACKET, 0, channel));
    const char *bad_ims = "+EIMSCMT: ,10\r\n00000000000000000000\r\n";
    events(10, bad_ims, strlen(bad_ims));
    assert(ack_count == 2);
    char sent[80] = {0};
    assert(write(channel[1], "\r\nOK\r\n", 6) == 6);
    assert(confirm_delivery(channel[0]) == 0);
    assert(read(channel[1], sent, sizeof sent - 1) > 0 &&
           !strcmp(sent, "AT+CNMA=1, 2, \"0000\"\r"));
    const char *err = "\r\n+CMS ERROR: 340\r\n";
    assert(write(channel[1], err, strlen(err)) == (ssize_t)strlen(err));
    assert(confirm_delivery(channel[0]) == 1 && !ack_count);
    assert(read(channel[1], sent, sizeof sent - 1) > 0 &&
           !strcmp(sent, "AT+EIMSCNMA=2, 3, \"00D300\"\r"));
    close(channel[0]);
    close(channel[1]);
    event_line(&streams[0], "+EAIC: 3");
    assert(!voice_events[0].ringing && !voice_events[0].offer_id);
    assert(!parse_offer(&voice_events[0], " 1,2"));
    assert(!parse_offer(&voice_events[0], " 1,,129,0,42blah"));
    assert(!parse_offer(&voice_events[0], " 1,,129,0,-1"));
    const char *part = "+EAIC: 2,\"\",129,";
    events(10, part, strlen(part));
    events(11, "OK\r", 3);
    events(10, "0,41\r", 5);
    assert(voice_events[0].offer_id == 2 && voice_events[0].offer_seq == 41 && !voice_events[0].ringing);
    int pair[2];
    assert(!socketpair(AF_UNIX, SOCK_SEQPACKET, 0, pair));
    assert(write(pair[1], "\r\nOK\r\n", 6) == 6);
    allow_offer(pair[0]);
    char request[64] = {0};
    assert(read(pair[1], request, 63) > 0 && !strcmp(request, "AT+EAIC=0,2,41\r"));
    assert(!voice_events[0].offer_id && !voice_events[0].ringing);
    close(pair[0]);
    close(pair[1]);
    event_line(&streams[0], "+CRING: VOICE");
    assert(voice_events[0].ringing);
    event_line(&streams[0], "NO CARRIER");
    assert(!voice_events[0].ringing);
    char who[20] = "";
    assert(parse_call("+CLCC: 1, 1, 4, 0, 0, \"12345678901\",145", who) == INCOMING);
    assert(!strcmp(who, "+12345678901"));
    assert(parse_call("+CLCC: 1,0,0,0,0", who) == ACTIVE);
    assert(ussd_valid("*105#") && !ussd_valid("*1#\rAT"));
    char id[16] = {0};
    char good[] = "AT+CGSN\r\n+CGSN: \"123456789012345\"\r\nOK\r\n";
    char plain[] = "\r\n123456789012345\r\nOK\r\n";
    char malformed[] = "1234567890123456\n000000000000000\n+CREG: 123456789012345\n";
    assert(parse_cgsn(good, id) && valid_imei(id));
    assert(parse_cgsn(plain, id) && !parse_cgsn(malformed, id));
    int first[2], second[2];
    assert(!socketpair(AF_UNIX, SOCK_SEQPACKET, 0, first));
    assert(!socketpair(AF_UNIX, SOCK_SEQPACKET, 0, second));
    secondary_cmd = second[0];
    secondary_noti = 17;
    struct operation dial = {.action = 'd', .number = "12345678901"};
    for (int i = 1; i <= 2; i++) {
        dial.slot = i;
        int target = i == 1 ? first[1] : second[1];
        int other = i == 1 ? second[1] : first[1];
        assert(write(target, "\r\nOK\r\n", 6) == 6);
        call_command(first[0], second[0], &dial);
        assert(state == DIALING && call_slot == i);
        char buf[64] = {0};
        assert(read(target, buf, 63) > 0 && !strcmp(buf, "ATD12345678901;\r"));
        assert(recv(other, buf, sizeof buf, MSG_DONTWAIT) < 0 && errno == EAGAIN);
        struct operation digit = {.action = 'v', .slot = i, .number = "1", .expiry = since + 4500};
        call_command(first[0], second[0], &digit);
        state = ACTIVE;
        digit.slot = 3 - i;
        call_command(first[0], second[0], &digit);
        digit.slot = i;
        digit.expiry--;
        call_command(first[0], second[0], &digit);
        digit.expiry++;
        strcpy(digit.number, "0\r");
        call_command(first[0], second[0], &digit);
        assert(recv(target, buf, sizeof buf, MSG_DONTWAIT)<0 && errno==EAGAIN);
        digit.number[1] = 0;
        for (const char *key = "1234567890*#"; *key; key++) {
            char expected[32];
            digit.number[0] = *key;
            snprintf(expected, sizeof expected, "AT+VTS=%c\r", *key);
            assert(write(target, "\r\nOK\r\n", 6) == 6);
            call_command(first[0], second[0], &digit);
            memset(buf, 0, sizeof buf);
            assert(read(target, buf, 63)>0 && !strcmp(buf, expected));
            assert(recv(other, buf, sizeof buf, MSG_DONTWAIT)<0 && errno==EAGAIN);
        }
        struct operation hang = {.action = 'h'};
        assert(write(target, "\r\nOK\r\n", 6) == 6);
        call_command(first[0], second[0], &hang);
        memset(buf, 0, sizeof buf);
        assert(read(target, buf, 63) > 0 && !strcmp(buf, "AT+CHUP\r"));
        assert(write(target, "\r\nOK\r\n", 6) == 6);
        calls(i == 1 ? first[0] : second[0]);
        assert(!state && read(target, buf, 63) > 0);
    }
    // Local socket pairs only. Never exercise this on a radio.
    for (int slot=1;slot<=2;slot++) {
        struct operation short_dial={.action='d',.slot=slot,.number="112"};
        int target=slot==1?first[1]:second[1];
        char cmd[32]={0};
        assert(write(target,"\r\nOK\r\n",6)==6);
        call_command(first[0],second[0],&short_dial);
        assert(state==DIALING && call_slot==slot && read(target,cmd,sizeof cmd)>0);
        assert(!strcmp(cmd,"ATD112;\r"));
        state=IDLE;
        *peer=0;
    }
    puts("Short voice numbers on both mock SIMs OK");
    const char *ring2 = "+EAIC: 2,\"\",129,0,45\r\n+CRING: VOICE\r\n";
    events(secondary_noti, ring2, strlen(ring2));
    assert(voice_events[1].offer_id && voice_events[1].ringing && !voice_events[0].offer_id);
    assert(write(second[1], "\r\nOK\r\n", 6) == 6);
    allow_offer(second[0]);
    memset(request, 0, sizeof request);
    assert(read(second[1], request, 63) > 0 && !strcmp(request, "AT+EAIC=0,2,45\r"));
    assert(write(second[1], "\r\nOK\r\n", 6) == 6);
    calls(second[0]);
    assert(call_slot == 2 && state == INCOMING && read(second[1], request, 63) > 0);
    struct operation answer = {.action = 'a'};
    assert(write(second[1], "\r\nOK\r\n", 6) == 6);
    call_command(first[0], second[0], &answer);
    memset(request, 0, sizeof request);
    assert(read(second[1], request, 63) > 0 && !strcmp(request, "ATA\r"));
    puts("Both SIM voice channels, SIM2 offer/answer and CGSN parsing OK");
    puts("Inbound GSM7, Cyrillic, UDH, SMS save, USSD and incoming calls OK");
}
