#include <ctype.h>
#include <curl/curl.h>
#include <grp.h>
#include <libxml/HTMLparser.h>
#include <libxml/uri.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>

static char payload[2 * 1024 * 1024 + 1];
static size_t used;
static int lines, images, download;
static size_t limit = sizeof payload - 1;
static size_t receive(char *ptr, size_t size, size_t n, void *data) {
    (void)data;
    size_t count = size * n;
    if (count > limit - used)
        return 0;
    if (download) {
        if (fwrite(ptr, 1, count, stdout) != count)
            return 0;
    } else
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
static int resolve(const xmlNode *node, const char *attr, const char *url, char *out) {
    *out = 0;
    xmlChar *ref = xmlGetProp(node, BAD_CAST attr);
    if (!ref)
        return 0;
    xmlChar *full = *ref && *ref != '#' ? xmlBuildURI(ref, BAD_CAST url) : NULL;
    if (full && xmlStrlen(full) < 1024 && web((char *)full) && !strpbrk((char *)full, "\r\n\t"))
        strcpy(out, (char *)full);
    xmlFree(full);
    xmlFree(ref);
    return *out != 0;
}
// Plain text, text<TAB>target, or alt<TAB>image<TAB>optional target.
static void walk(const xmlNode *node, const char *url, int depth, const char *link) {
    if (depth > 70)
        return;
    for (; node && lines < 450; node = node->next) {
        const char *tag = (char *)node->name;
        if (node->type == XML_TEXT_NODE) {
            char s[1200];
            clean(s, node->content, sizeof s);
            if (*s) {
                printf("%s%s%s\n", s, *link ? "\t" : "", link);
                lines++;
            }
        }
        if (node->type != XML_ELEMENT_NODE || !strcmp(tag, "script") || !strcmp(tag, "style") ||
            !strcmp(tag, "head") || !strcmp(tag, "svg") || !strcmp(tag, "template"))
            continue;
        char dest[1024];
        if (!strcmp(tag, "a")) {
            resolve(node, "href", url, dest);
            walk(node->children, url, depth + 1, dest);
        } else if (!strcmp(tag, "img") && images < 32 &&
                   (resolve(node, "data-src", url, dest) || resolve(node, "src", url, dest))) {
            xmlChar *alt = xmlGetProp(node, BAD_CAST "alt");
            char label[144];
            clean(label, alt, sizeof label);
            xmlFree(alt);
            printf("%s\t%s\t%s\n", *label ? label : "Изображение", dest, link);
            lines++;
            images++;
        } else
            walk(node->children, url, depth + 1, link);
    }
}
int main(int argc, char **argv) {
    download = argc == 3 && !strcmp(argv[2], "--download");
    int image = argc == 3 && !strcmp(argv[2], "--image");
    if (download)
        limit = 64UL << 20;
    if ((argc != 2 && !image && !download) || !web(argv[1]))
        return 1;
    struct rlimit mem = {80 << 20, 80 << 20};
    if (setrlimit(RLIMIT_AS, &mem) < 0)
        return 1;
    if (!getuid() && (setgroups(0, NULL) || setgid(3003) || setuid(65534)))
        return 1;
    alarm(download ? 185 : 25);
    CURL *c = curl_easy_init();
    if (!c)
        return 1;
    curl_easy_setopt(c, CURLOPT_URL, argv[1]);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, receive);
    curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, download ? 180L : image ? 10L : 20L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 8L);
    curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(c, CURLOPT_CAINFO, "/etc/ssl/certs/ca-certificates.crt");
    curl_easy_setopt(c, CURLOPT_USERAGENT, "Mozilla/5.0 (Linux; Mobile) CT07/4.0");
    CURLcode code = curl_easy_perform(c);
    if (code) {
        if (!download && !image)
            printf("Ошибка сети %d\n%s\n", code, curl_easy_strerror(code));
        curl_easy_cleanup(c);
        return 2;
    }
    char *url = NULL;
    curl_easy_getinfo(c, CURLINFO_EFFECTIVE_URL, &url);
    char *type = NULL;
    curl_easy_getinfo(c, CURLINFO_CONTENT_TYPE, &type);
    if (download || image) {
        if (image && fwrite(payload, 1, used, stdout) != used)
            return 1;
        curl_easy_cleanup(c);
        return !used || fflush(stdout) || ferror(stdout);
    }
    if (type && !strncasecmp(type, "image/", 6)) {
        printf("Изображение\t%s\t\n", url);
        curl_easy_cleanup(c);
        return 0;
    }
    if (type && strncasecmp(type, "text/", 5) && strncasecmp(type, "application/xhtml+xml", 21)) {
        printf("Файл для загрузки\t%s\nОткройте Функции → Скачать\n", url);
        curl_easy_cleanup(c);
        return 0;
    }
    htmlDocPtr doc = htmlReadMemory(payload, used, url, "UTF-8",
                                    HTML_PARSE_NOERROR | HTML_PARSE_NOWARNING | HTML_PARSE_NONET);
    if (doc) {
        char base[1024];
        xmlNode *root = xmlDocGetRootElement(doc);
        for (xmlNode *n = root ? root->children : NULL; n; n = n->next)
            if (!xmlStrcmp(n->name, BAD_CAST "head"))
                for (xmlNode *j = n->children; j; j = j->next)
                    if (!xmlStrcmp(j->name, BAD_CAST "base") && resolve(j, "href", url, base)) {
                        url = base;
                        break;
                    }
        walk(root, url, 0, "");
        xmlFreeDoc(doc);
    }
    curl_easy_cleanup(c);
    return lines ? 0 : 3;
}
