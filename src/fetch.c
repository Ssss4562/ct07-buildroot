#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <curl/curl.h>
#include <libxml/HTMLparser.h>
#include <libxml/uri.h>
#include <sys/resource.h>
#include <unistd.h>
#include <grp.h>

static char payload[2 * 1024 * 1024 + 1];
static size_t used;
static int lines;
static size_t receive(char *ptr, size_t size, size_t n, void *data) {
    (void)data;
    size_t count = size * n;
    if (count > sizeof(payload) - 1 - used)
        return 0;
    memcpy(payload + used, ptr, count);
    used += count;
    return count;
}
static void clean(char *to, const xmlChar *from, size_t limit) {
    size_t i = 0;
    for (; from && *from && i + 4 < limit; from++) {
        if (*from <= 32 || *from == 127) {
            if (i && to[i - 1] != ' ')
                to[i++] = ' ';
        } else
            to[i++] = *from;
    }
    while (i && to[i - 1] == ' ')
        i--;
    to[i] = 0;
}
static int web(const char *url) {
    return !strncasecmp(url, "https://", 8) || !strncasecmp(url, "http://", 7);
}
static void walk(const xmlNode *node, const char *url, int depth) {
    if (depth > 70)
        return;
    for (; node && lines < 450; node = node->next) {
        const char *tag = (char *)node->name;
        if (node->type == XML_TEXT_NODE) {
            char s[1200];
            clean(s, node->content, sizeof s);
            if (*s) {
                puts(s);
                lines++;
            }
        }
        if (node->type != XML_ELEMENT_NODE || !strcmp(tag, "script") || !strcmp(tag, "style") ||
            !strcmp(tag, "head") || !strcmp(tag, "svg") || !strcmp(tag, "template"))
            continue;
        if (!strcmp(tag, "a")) {
            xmlChar *ref = xmlGetProp(node, BAD_CAST "href");
            xmlChar *str = xmlNodeGetContent(node);
            xmlChar *full = ref ? xmlBuildURI(ref, BAD_CAST url) : NULL;
            char label[320], dest[1024];
            clean(label, str, sizeof label);
            clean(dest, full, sizeof dest);
            if (web(dest) && *label && ref[0] != '#') {
                printf("%s\t%s\n", label, dest);
                lines++;
            } else if (*label) {
                puts(label);
                lines++;
            }
            xmlFree(str);
            xmlFree(full);
            xmlFree(ref);
        } else
            walk(node->children, url, depth + 1);
    }
}
int main(int argc, char **argv) {
    if (argc != 2 || !web(argv[1]))
        return 1;
    struct rlimit mem = {80 << 20, 80 << 20};
    if (setrlimit(RLIMIT_AS, &mem) < 0)
        return 1;
    if (!getuid() && (setgroups(0, NULL) || setgid(3003) || setuid(65534)))
        return 1;
    alarm(25);
    CURL *c = curl_easy_init();
    if (!c)
        return 1;
    curl_easy_setopt(c, CURLOPT_URL, argv[1]);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, receive);
    curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 20L);
    curl_easy_setopt(c, CURLOPT_CAINFO, "/etc/ssl/certs/ca-certificates.crt");
    curl_easy_setopt(c, CURLOPT_USERAGENT, "CT07/1.0 (Linux; text browser)");
    CURLcode code = curl_easy_perform(c);
    if (code) {
        printf("Ошибка сети %d\n%s\n", code, curl_easy_strerror(code));
        curl_easy_cleanup(c);
        return 2;
    }
    char *url = NULL;
    curl_easy_getinfo(c, CURLINFO_EFFECTIVE_URL, &url);
    htmlDocPtr doc = htmlReadMemory(payload, used, url, "UTF-8",
                                    HTML_PARSE_NOERROR | HTML_PARSE_NOWARNING | HTML_PARSE_NONET);
    if (doc) {
        walk(xmlDocGetRootElement(doc), url, 0);
        xmlFreeDoc(doc);
    }
    curl_easy_cleanup(c);
    return lines ? 0 : 3;
}
