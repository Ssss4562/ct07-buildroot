#pragma once
#include <libxml/HTMLparser.h>
#include <libxml/uri.h>
#include <stdio.h>
#include <strings.h>
#include "text-copy.h"

struct html_page {
    FILE *out;
    int lines, images;
};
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
static int resolve(const xmlNode *node, const char *attr, const char *url, char *out,
                   size_t capacity) {
    *out = 0;
    xmlChar *ref = xmlGetProp(node, BAD_CAST attr);
    if (!ref)
        return 0;
    xmlChar *full = *ref && *ref != '#' ? xmlBuildURI(ref, BAD_CAST url) : NULL;
    if (full && web((char *)full) && !strpbrk((char *)full, "\r\n\t"))
        copy_text(out, capacity, (char *)full);
    xmlFree(full);
    xmlFree(ref);
    return *out != 0;
}
// Plain text, text<TAB>target, or alt<TAB>image<TAB>optional target.
static void walk(struct html_page *page, const xmlNode *node, const char *url, int depth,
                 const char *link) {
    if (depth > 70)
        return;
    for (; node && page->lines < 450; node = node->next) {
        const char *tag = (char *)node->name;
        if (node->type == XML_TEXT_NODE) {
            char s[1200];
            clean(s, node->content, sizeof s);
            if (*s) {
                fprintf(page->out, "%s%s%s\n", s, *link ? "\t" : "", link);
                page->lines++;
            }
        }
        if (node->type != XML_ELEMENT_NODE || !strcmp(tag, "script") || !strcmp(tag, "style") ||
            !strcmp(tag, "head") || !strcmp(tag, "svg") || !strcmp(tag, "template"))
            continue;
        char dest[1024];
        if (!strcmp(tag, "a")) {
            resolve(node, "href", url, dest, sizeof dest);
            walk(page, node->children, url, depth + 1, dest);
        } else if (!strcmp(tag, "img") && page->images < 32 &&
                   (resolve(node, "data-src", url, dest, sizeof dest) ||
                    resolve(node, "src", url, dest, sizeof dest))) {
            xmlChar *alt = xmlGetProp(node, BAD_CAST "alt");
            char label[144];
            clean(label, alt, sizeof label);
            xmlFree(alt);
            fprintf(page->out, "%s\t%s\t%s\n", *label ? label : "Изображение", dest, link);
            page->lines++;
            page->images++;
        } else
            walk(page, node->children, url, depth + 1, link);
    }
}
static int html_page_write(FILE *out, const char *data, int size, const char *url) {
    struct html_page page = {.out = out};
    htmlDocPtr doc = htmlReadMemory(data, size, url, "UTF-8",
                                    HTML_PARSE_NOERROR | HTML_PARSE_NOWARNING | HTML_PARSE_NONET);
    if (doc) {
        char base[1024];
        xmlNode *root = xmlDocGetRootElement(doc);
        for (xmlNode *n = root ? root->children : NULL; n; n = n->next)
            if (!xmlStrcmp(n->name, BAD_CAST "head"))
                for (xmlNode *j = n->children; j; j = j->next)
                    if (!xmlStrcmp(j->name, BAD_CAST "base") &&
                        resolve(j, "href", url, base, sizeof base)) {
                        url = base;
                        break;
                    }
        walk(&page, root, url, 0, "");
        xmlFreeDoc(doc);
    }
    return page.lines;
}
