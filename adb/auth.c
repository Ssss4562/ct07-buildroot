// Device side of classic ADB AUTH. Only a host that signed this transport's
// challenge may ask for approval. Never display or execute the host comment.
#include <mbedtls/rsa.h>
#include <mbedtls/base64.h>
#include <mbedtls/sha256.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <sys/stat.h>
#include <fcntl.h>

#define REQUEST "/run/adb-request"
#define REPLY "/run/adb-reply"
#define TRUST "/run/phone/.adb-trusted"
#define PROOF 276
void adb_auth_init(void) {
    unlink(REQUEST);
    unlink(REPLY);
}
int adb_auth_generate_token(void *token, size_t size) {
    FILE *f = fopen("/dev/urandom", "re");
    if (!f) return 0;
    size_t n = fread(token, 1, size, f);
    fclose(f);
    return n == size ? (int)n : 0;
}
static void hex(char *out, const unsigned char *in, size_t n) {
    for (size_t i = 0; i < n; i++)
        snprintf(out + 2*i, 3, "%02X", in[i]);
}
static int trusted(const char *hash) {
    FILE *f = fopen(TRUST, "re");
    char line[80];
    if (!f) return 0;
    int ok = 0;
    while (fgets(line, sizeof line, f))
        if (strlen(line) == 65 && line[64] == '\n' && !memcmp(line, hash, 64)) {
            ok = 1;
            break;
        }
    fclose(f);
    return ok;
}
static int approve(const char *hash) {
    if (trusted(hash)) return 1;
    unsigned char salt[16];
    char id[33], response[40], action;
    if (!adb_auth_generate_token(salt, sizeof salt)) return 0;
    hex(id, salt, sizeof salt);
    unlink(REPLY);
    unlink(REQUEST ".tmp");
    FILE *f = fopen(REQUEST ".tmp", "wex");
    if (!f) return 0;
    fchmod(fileno(f), 0600);
    fprintf(f, "%s %s\n", id, hash);
    if (fclose(f) || rename(REQUEST ".tmp", REQUEST)) return 0;
    int allowed = 0;
    for (int i = 0; i < 600; i++) {
        usleep(100000);
        if (access(REQUEST, F_OK)) break;
        f = fopen(REPLY, "re");
        if (!f) continue;
        int valid = fscanf(f, "%32s %c", response, &action) == 2 && !strcmp(id, response);
        fclose(f);
        unlink(REPLY);
        if (!valid) continue;
        if (action == 'S') {
            int fd = open(TRUST, O_CREAT|O_APPEND|O_WRONLY|O_CLOEXEC|O_NOFOLLOW, 0600);
            if (fd >= 0) {
                allowed = dprintf(fd, "%s\n", hash) == 65 && fsync(fd) == 0;
                close(fd);
            }
        } else if (action == 'Y') allowed = 1;
        break;
    }
    unlink(REQUEST);
    return allowed;
}
int ct07_auth_key(const unsigned char *data, size_t size, const unsigned char *proofs, unsigned count) {
    // Android RSAPublicKey is 524 bytes, encoded as 700 base64 characters.
    unsigned char raw[524], n[256], e[4], digest[32];
    char hash[65];
    size_t len;
    if (!count || size < 700 || (size > 700 && data[700] != ' ' && data[700] != 0) ||
        mbedtls_base64_decode(raw, sizeof raw, &len, data, 700) || len != sizeof raw ||
        memcmp(raw, "\100\0\0\0", 4)) return 0;
    for (int i = 0; i < 256; i++) n[i] = raw[8+255-i];
    for (int i = 0; i < 4; i++) e[i] = raw[523-i];
    mbedtls_rsa_context key;
    mbedtls_rsa_init(&key);
    int ok = 0;
    if (!mbedtls_rsa_import_raw(&key, n, 256, NULL, 0, NULL, 0, NULL, 0, e, 4) &&
        !mbedtls_rsa_complete(&key) && !mbedtls_rsa_check_pubkey(&key) &&
        mbedtls_rsa_get_bitlen(&key) == 2048) {
        for (unsigned i = 0; i < count; i++) {
            const unsigned char *proof = proofs + i*PROOF;
            if (!mbedtls_rsa_pkcs1_verify(&key, MBEDTLS_MD_SHA1, 20, proof, proof+20)) {
                ok = 1;
                break;
            }
        }
    }
    mbedtls_rsa_free(&key);
    if (!ok || mbedtls_sha256(raw, sizeof raw, digest, 0)) return 0;
    hex(hash, digest, 32);
    return approve(hash);
}
