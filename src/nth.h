// Decode NTH assets in the unprivileged picture helper. No member names reach the filesystem.
#include <libxml/parser.h>
#include <stdint.h>
#include <strings.h>
#include <ctype.h>
static unsigned char *zipbuf;
static size_t ziplen, directory;
static unsigned entries;
static unsigned le16(const unsigned char *p) { return p[0] | (p[1] << 8); }
static unsigned le32(const unsigned char *p) { return le16(p) | (le16(p + 2) << 16); }
static int zip_open(void) {
    if (fseek(stdin, 0, SEEK_END))
        return 0;
    long len = ftell(stdin);
    if (len < 22 || len > (16 << 20) || fseek(stdin, 0, SEEK_SET))
        return 0;
    ziplen = len;
    zipbuf = malloc(len);
    if (!zipbuf || fread(zipbuf, 1, len, stdin) != (size_t)len)
        return 0;
    for (long i = len - 22; i >= 0 && i >= len - 65557; i--) {
        const unsigned char *p = zipbuf + i;
        if (le32(p) != 0x06054b50 || le16(p + 20) != len - i - 22)
            continue;
        entries = le16(p + 10);
        directory = le32(p + 16);
        return entries <= 1024 && directory <= (size_t)i && le32(p + 12) <= i - directory;
    }
    return 0;
}
static unsigned char *member(const char *name, int max, int *n) {
    size_t off = directory;
    for (unsigned i = 0; i < entries; i++) {
        if (off > ziplen || ziplen - off < 46)
            break;
        unsigned char *p = zipbuf + off;
        if (le32(p) != 0x02014b50)
            break;
        int len = le16(p + 28);
        off += 46 + len + le16(p + 30) + le16(p + 32);
        if (off > ziplen)
            break;
        if (strlen(name) != (size_t)len || strncasecmp(name, (char *)p + 46, len))
            continue;
        size_t local = le32(p + 42), size = le32(p + 24), packed = le32(p + 20);
        if (!size || size > (size_t)max || local > ziplen || ziplen - local < 30 ||
            le32(zipbuf + local) != 0x04034b50 || (le16(p + 8) & 1))
            return NULL;
        local += 30 + le16(zipbuf + local + 26) + le16(zipbuf + local + 28);
        if (local > ziplen || packed > ziplen - local)
            return NULL;
        unsigned char *out = malloc(size + 1);
        if (!out)
            return NULL;
        if (le16(p + 10) == 0 && packed == size)
            memcpy(out, zipbuf + local, size);
        else if (le16(p + 10) != 8 ||
                 stbi_zlib_decode_noheader_buffer((char *)out, size, (char *)zipbuf + local,
                                                  packed) != (int)size) {
            free(out);
            return NULL;
        }
        uint32_t crc = ~0u;
        for (size_t j = 0; j < size; j++) {
            crc ^= out[j];
            for (int k = 0; k < 8; k++)
                crc = (crc >> 1) ^ (0xedb88320u & -(crc & 1));
        }
        if (~crc != le32(p + 16)) {
            free(out);
            return NULL;
        }
        out[size] = 0;
        *n = size;
        return out;
    }
    return NULL;
}
static int theme_image(xmlNode *node, unsigned char *dst) {
    xmlChar *name = xmlGetProp(node, BAD_CAST "src");
    if (!name)
        name = xmlGetProp(node, BAD_CAST "src_main");
    if (!name)
        return 0;
    for (char *s = (char *)name; *s; s++)
        if (*s == '\\')
            *s = '/';
    int len, w, h, c;
    unsigned char *buf = member((char *)name, 6 << 20, &len);
    xmlFree(name);
    if (!buf)
        return 0;
    unsigned char *img = stbi_load_from_memory(buf, len, &w, &h, &c, 3);
    free(buf);
    if (!img)
        return 0;
    for (int y = 0; y < 320; y++)
        for (int x = 0; x < 240; x++)
            memcpy(dst + 3 * (y * 240 + x), img + 3 * ((y * h / 320) * w + x * w / 240), 3);
    stbi_image_free(img);
    return 1;
}
static int nth(void) {
    if (!zip_open())
        return 1;
    int len;
    unsigned char *buf = member("theme_descriptor.xml", 256 << 10, &len);
    if (!buf)
        buf = member("theme.xml", 256 << 10, &len);
    if (!buf)
        return 1;
    xmlDoc *doc =
        xmlReadMemory((char *)buf, len, NULL, NULL,
                      XML_PARSE_NONET | XML_PARSE_NO_XXE | XML_PARSE_NOERROR | XML_PARSE_NOWARNING);
    free(buf);
    xmlNode *root = doc ? xmlDocGetRootElement(doc) : NULL;
    if (!root || doc->intSubset || doc->extSubset || xmlStrcasecmp(root->name, BAD_CAST "theme"))
        return 1;
    static unsigned char wall[320 * 240 * 3], menu[sizeof wall];
    unsigned accent = 0x92e9ff;
    int home = 0, back = 0;
    for (xmlNode *p = root->children; p; p = p->next) {
        if (p->type != XML_ELEMENT_NODE)
            continue;
        const char *tag = (char *)p->name;
        if (!strcasecmp(tag, "wallpaper") && !home)
            home = theme_image(p, wall);
        if ((!strcasecmp(tag, "background") || !strcasecmp(tag, "menu_background")) && !back)
            back = theme_image(p, menu);
        if (!strcasecmp(tag, "colorscheme") || !strcasecmp(tag, "colour_scheme")) {
            xmlChar *a = xmlGetProp(p, BAD_CAST "color");
            if (a && strlen((char *)a) == 7 && *a == '#' &&
                strspn((char *)a + 1, "0123456789abcdefABCDEF") == 6)
                accent = strtoul((char *)a + 1, NULL, 16);
            xmlFree(a);
        }
    }
    xmlFreeDoc(doc);
    free(zipbuf);
    if (!home && !back)
        return 1;
    if (!home)
        memcpy(wall, menu, sizeof wall);
    if (!back)
        memcpy(menu, wall, sizeof menu);
    if (fwrite(&accent, 4, 1, stdout) != 1 || fwrite(wall, sizeof wall, 1, stdout) != 1 ||
        fwrite(menu, sizeof menu, 1, stdout) != 1 || fflush(stdout))
        return 1;
    return 0;
}
