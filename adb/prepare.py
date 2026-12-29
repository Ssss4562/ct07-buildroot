"""Adapt Buildroot's patched AOSP device daemon for CT07, USB only."""
from pathlib import Path
src = Path("core/adbd")
p = src / 'adb.c'
s = p.read_text()
a = s.index('#if !ADB_HOST\nstatic int should_drop_privileges()')
b = s.index('int adb_main(',a)
s = s[:a]+s[b:]
a = s.index('    //property_get("ro.adb.secure"')
b = s.index('#endif\n\n    if (is_daemon)',a)
s = s[:a]+'''    if (access(USB_FFS_ADB_EP0, F_OK) != 0)
        return 1;
    adb_auth_init();
    usb_init();
'''+s[b:]
s = s.replace('umask(000);', 'umask(022);').replace('    start_device_log();','')
s = s.replace('"occam",','"ct07",').replace('"Nexus 4",','"Ctyon CT07",').replace('"mako",','"ct07",')
s = s.replace('static int auth_enabled = 0;', '')
s = s.replace('    ret = adb_auth_generate_token(', '    t->auth_pending = 0;\n    ret = adb_auth_generate_token(')
s = s.replace('    memcpy(p->data, t->token, ret);', '    t->auth_pending = 1;\n    memcpy(p->data, t->token, ret);')
a = s.index('        parse_banner((char*) p->data, t);')
b = s.index('    case A_OPEN:',a)
s = s[:a]+'''        t->connection_state = CS_HOST;
        t->proof_count = 0;
        send_auth_request(t);
        break;

    case A_AUTH:
        if (t->online || !t->auth_pending) break;
        t->auth_pending = 0;
        if (p->msg.arg0 == ADB_AUTH_SIGNATURE && p->msg.data_length == 256 && t->proof_count < 8) {
            unsigned char *proof = t->proofs + 276 * t->proof_count++;
            memcpy(proof, t->token, 20);
            memcpy(proof + 20, p->data, 256);
            send_auth_request(t);
        } else if (p->msg.arg0 == ADB_AUTH_RSAPUBLICKEY) {
            extern int ct07_auth_key(const unsigned char *, size_t, const unsigned char *, unsigned);
            if (ct07_auth_key(p->data, p->msg.data_length, t->proofs, t->proof_count))
                adb_auth_verified(t);
            t->proof_count = 0;
        }
        break;

''' + s[b:]
# Service names without a trailing NUL are valid with recent host tools.
s = s.replace('name[p->msg.data_length > 0 ? p->msg.data_length - 1 : 0] = 0;',
              'if (p->msg.data_length >= sizeof(p->data)) break;\n            name[p->msg.data_length] = 0;')
p.write_text(s)
p = src / 'adb.h'
p.write_text(p.read_text().replace('unsigned char token[TOKEN_SIZE];','int auth_pending; unsigned proof_count; unsigned char proofs[8*276];\n    unsigned char token[TOKEN_SIZE];'))
p = src / 'services.c'
s = p.read_text()
s = s.replace('pid_t pid = (pid_t)cookie;', 'pid_t pid = (pid_t)(intptr_t)cookie;')
s = s.replace('sti->cookie = (void*)pid;', 'sti->cookie = (void*)(intptr_t)pid;')
s = s.replace('    sti = malloc(sizeof(stinfo));\n    if(sti == 0) fatal("cannot allocate stinfo");\n    sti->func = subproc_waiter_service;',
              '    if (ret_fd < 0) return -1;\n    sti = malloc(sizeof(stinfo));\n    if(sti == 0) fatal("cannot allocate stinfo");\n    sti->func = subproc_waiter_service;')
a = s.index('    if(!strncmp(name, "tcp:", 4)) {',s.index('int service_to_fd('))
b = s.index('    if (ret >= 0) {\n        close_on_exec(ret);',a)
s = s[:a]+'''    if (!strncmp(name, "shell:", 6)) {
        ret = create_subproc_thread(name[6] ? name + 6 : NULL);
    } else if (!strcmp(name, "sync:")) {
        ret = create_service_thread(file_sync_service, NULL);
    } else if (!strncmp(name, "tcp:", 4)) {
        char *end;
        long port = strtol(name + 4, &end, 10);
        if (!*end && port > 0 && port <= 65535)
            ret = socket_loopback_client(port, SOCK_STREAM);
    }
''' +s[b:]
p.write_text(s)
p = src / 'usb_linux_client.c'
s = p.read_text().replace("h->bulk_out = -1;\n    h->bulk_out = -1;", "h->bulk_out = -1;\n    h->bulk_in = -1;")
p.write_text(s)
