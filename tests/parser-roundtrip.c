// Offline property tests. Each input generates a contact, an Object Push
// transfer description and a small HTML page. No device or network access.
#define _GNU_SOURCE
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include "vcard.h"
#include "html-page.h"
#include "../bluetooth/obex.h"

static void contact(const char *name, const char *number) {
    char *text = NULL;
    size_t size = 0;
    FILE *f = open_memstream(&text, &size);
    assert(f);
    vcard_write(f, name, number);
    assert(!fclose(f));
    f = fmemopen(text, size, "r");
    struct vcard card;
    assert(f && vcard_next(f, &card));
    assert(!strcmp(card.name, name) && !strcmp(card.number, number));
    assert(!vcard_next(f, &card));
    fclose(f);
    free(text);
}

static void object(const char *name, uint32_t length) {
    uint8_t bytes[OPP_PACKET];
    int n = ob_metadata(bytes, sizeof bytes, name, length);
    assert(n > 0);
    struct obex_headers h;
    assert(ob_headers(bytes, n, &h));
    assert(!strcmp(h.name, name) && h.has_size && h.length == length);
    assert(!ob_headers(bytes, n - 1, &h));
}

static void page(const char *name, const char *id, int use_base) {
    const char *url = "https://example.invalid/path/";
    const char *base = use_base ? "<head><base href='/photos/'></head>" : "";
    const char *dir = use_base ? "photos" : "path";
    char html[512], expected[512];
    int n = snprintf(html, sizeof html,
                     "%s<body><a href='item%s'>%s<img src='%s.png' alt='photo'></a></body>",
                     base, id, name, id);
    assert(n > 0 && (size_t)n < sizeof html);
    int m = snprintf(expected, sizeof expected,
                     "%s\thttps://example.invalid/%s/item%s\n"
                     "photo\thttps://example.invalid/%s/%s.png\thttps://example.invalid/%s/item%s\n",
                     name, dir, id, dir, id, dir, id);
    assert(m > 0 && (size_t)m < sizeof expected);
    char *text = NULL;
    size_t len = 0;
    FILE *f = open_memstream(&text, &len);
    assert(f && html_page_write(f, html, n, url) == 2);
    assert(!fclose(f) && !strcmp(text, expected));
    free(text);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    static const char *const letters[] = {"A", "я", "Ё", "9", "λ", "漢", ",", ";", "\\", "🙂"};
    char name[80] = "A", number[36] = "+123";
    size_t used = 1, digits = 4;
    uint32_t bytes = 0;
    for (size_t i = 0; i < size; i++) {
        const char *part = letters[data[i] % (sizeof letters / sizeof *letters)];
        if (copy_text(name + used, sizeof name - used, part))
            used += strlen(part);
        if (digits + 1 < sizeof number) number[digits++] = '0' + data[i] % 10;
        bytes = (bytes * 31 + data[i]) % (OPP_MAX + 1);
    }
    contact(name, number);
    for (char *p = name; *p; p++)
        if (*p == '\\') *p = '_';
    object(name, bytes);
    page(name, number + 1, bytes & 1);
    return 0;
}
