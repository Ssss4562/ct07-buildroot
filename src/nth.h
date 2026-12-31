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
#include "nth-format.h"
static struct nth_style style;
static xmlNode *child(xmlNode *parent, const char *tag) {
    for (xmlNode *p = parent ? parent->children : NULL; p; p = p->next) {
        if (p->type != XML_ELEMENT_NODE || xmlStrcasecmp(p->name, BAD_CAST tag))
            continue;
        xmlChar *display = xmlGetProp(p, BAD_CAST "display");
        int primary = !display || !xmlStrcasecmp(display, BAD_CAST "main");
        xmlFree(display);
        if (primary)
            return p;
    }
    return NULL;
}
static unsigned color_attr(xmlNode *p, const char *key, unsigned fallback) {
    xmlChar *a = p ? xmlGetProp(p, BAD_CAST key) : NULL;
    if (!a)
        return fallback;
    char *s = (char *)a;
    if (*s == '#')
        s++;
    else if (!strncasecmp(s, "0x", 2))
        s += 2;
    if (strlen(s) == 6 && strspn(s, "0123456789abcdefABCDEF") == 6)
        fallback = strtoul(s, NULL, 16);
    xmlFree(a);
    return fallback;
}
static unsigned color(xmlNode *p, unsigned fallback) {
    return color_attr(p, "color", fallback);
}
// DefineBitsLossless format 5 is zlib-compressed XRGB. DefineBitsLossless2
// stores premultiplied ARGB, which gives the same RGB layout over black.
static unsigned char *swf_bitmap(const unsigned char *p, unsigned n, int *w, int *h) {
    if (n <= 7 || p[2] != 5)
        return NULL;
    int width = le16(p + 3), height = le16(p + 5);
    if (width < 176 || width > 1024 || height < 208 || height > 1280 || height <= width)
        return NULL;
    int pixels = width * height;
    unsigned char *rgba = malloc(pixels * 4);
    if (!rgba || stbi_zlib_decode_buffer((char *)rgba, pixels * 4, (const char *)p + 7,
                                         n - 7) != pixels * 4) {
        free(rgba);
        return NULL;
    }
    for (int i = 0; i < pixels; i++)
        memmove(rgba + i * 3, rgba + i * 4 + 1, 3);
    *w = width;
    *h = height;
    return rgba;
}
// Read a full-size embedded bitmap, never execute a Flash movie or any scripts.
static unsigned char *swf_still(unsigned char *buf, int len, int *w, int *h) {
    if (len < 10 || (memcmp(buf, "CWS", 3) && memcmp(buf, "FWS", 3)))
        return NULL;
    unsigned size = le32(buf + 4);
    if (size < 14 || size > (8u << 20))
        return NULL;
    size -= 8;
    unsigned char *data = buf + 8, *expanded = NULL, *img = NULL;
    if (*buf == 'C') {
        expanded = malloc(size);
        if (!expanded ||
            stbi_zlib_decode_buffer((char *)expanded, size, (char *)data, len - 8) != (int)size) {
            free(expanded);
            return NULL;
        }
        data = expanded;
    } else if (size > (unsigned)len - 8)
        return NULL;
    size_t pos = (5 + 4 * (data[0] >> 3) + 7) / 8 + 4;
    for (int i = 0; i < 4096 && pos + 2 <= size; i++) {
        unsigned head = le16(data + pos), tag = head >> 6, n = head & 63;
        pos += 2;
        if (!tag)
            break;
        if (n == 63) {
            if (pos + 4 > size)
                break;
            n = le32(data + pos);
            pos += 4;
        }
        if (n > size - pos)
            break;
        if (tag == 20 || tag == 36) {
            img = swf_bitmap(data + pos, n, w, h);
            if (img)
                break;
        }
        if ((tag == 6 || tag == 21) && n >= 6 && data[pos + 2] == 255 && data[pos + 3] == 216) {
            int c;
            if (stbi_info_from_memory(data + pos + 2, n - 2, w, h, &c) && *w >= 176 && *h >= 208 &&
                *w <= 1024 && *h <= 1280 && *h > *w) {
                img = stbi_load_from_memory(data + pos + 2, n - 2, w, h, &c, 3);
                if (img)
                    break;
            }
        }
        pos += n;
    }
    free(expanded);
    return img;
}
static int image_attr(xmlNode *node, const char *key, unsigned char *dst, int icon) {
    if (!node)
        return 0;
    xmlChar *name = xmlGetProp(node, BAD_CAST (key ? key : "source"));
    if (!key && !name)
        name = xmlGetProp(node, BAD_CAST "src");
    if (!key && !name)
        name = xmlGetProp(node, BAD_CAST "src_main");
    if (!name)
        return 0;
    for (char *s = (char *)name; *s; s++)
        if (*s == '\\')
            *s = '/';
    int len, w, h, c, channels = icon ? 4 : 3;
    unsigned char *buf = member((char *)name, 6 << 20, &len);
    xmlFree(name);
    if (!buf)
        return 0;
    unsigned char *img = stbi_load_from_memory(buf, len, &w, &h, &c, channels);
    if (!img && !icon)
        img = swf_still(buf, len, &w, &h);
    free(buf);
    if (!img)
        return 0;
    int width = icon ? 50 : 240, height = icon ? 50 : 320;
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++)
            memcpy(dst + channels * (y * width + x),
                   img + channels * ((y * h / height) * w + x * w / width), channels);
    stbi_image_free(img);
    return 1;
}
static int theme_image(xmlNode *node, unsigned char *dst, int icon) {
    return image_attr(node, NULL, dst, icon);
}
static struct nth_focus_header focus={.magic=NTH_FOCUS_MAGIC};
static struct nth_frame frames[9][NTH_FOCUS_LIMIT];
static unsigned frame_count;

static void focus_frame(int id, const unsigned char *p,int w,int h,int delay){
    struct nth_frame *frame=&frames[id][focus.count[id]++];
    frame->ms=delay<20?100:delay>1000?1000:delay;
    for(int y=0;y<58;y++)for(int x=0;x<58;x++)
        memcpy(frame->rgba[y][x],p+4*((y*h/58)*w+x*w/58),4);
}
static void read_focus(xmlNode *p,int id,int legacy){
    xmlChar *name=xmlGetProp(p,BAD_CAST (legacy?"animating_grid":"anim-source"));
    if(!name) return;
    for(char *s=(char*)name;*s;s++)if(*s=='\\')*s='/';
    int len,w,h,c;
    unsigned char *data=member((char*)name,1<<20,&len);
    xmlFree(name);
    if(!data)return;
    if(stbi_info_from_memory(data,len,&w,&h,&c)&&w>0&&w<=256&&h>0&&h<=256){
        if(len>=6&&(!memcmp(data,"GIF87a",6)||!memcmp(data,"GIF89a",6))){
            stbi__context in;
            stbi__gif g={0};
            stbi__start_mem(&in,data,len);
            unsigned char *saved=calloc((size_t)w*h,4);
            int total=0;
            while(saved && focus.count[id]<NTH_FOCUS_LIMIT && total<5000){
                unsigned char *v=stbi__gif_load_next(&in,&g,&c,4,saved);
                if(!v||v==(unsigned char*)&in||w!=g.w||h!=g.h)break;
                focus_frame(id,v,w,h,g.delay);
                total+=frames[id][focus.count[id]-1].ms;
                if((g.eflags&0x1c)!=0x0c)memcpy(saved,v,(size_t)w*h*4);
            }
            free(saved);stbi_image_free(g.out);
        }else{
            unsigned char *img=stbi_load_from_memory(data,len,&w,&h,&c,4);
            if(img)focus_frame(id,img,w,h,100);
            stbi_image_free(img);
        }
    }
    free(data);
    frame_count+=focus.count[id];
}
static int write_focus(void){
    if(!frame_count)return 1;
    if(fwrite(&focus,sizeof focus,1,stdout)!=1)return 0;
    for(int i=0;i<9;i++)
        if(fwrite(frames[i],sizeof(struct nth_frame),focus.count[i],stdout)!=focus.count[i])return 0;
    return 1;
}
static void read_icons(xmlNode *grid, int legacy) {
    const char *ids[] = {"messages", "contacts",  "callregister", "settings", "gallery",
                         "media",    "organizer", "applications", "services"};
    for (xmlNode *p = grid ? grid->children : NULL; p; p = p->next) {
        if (p->type != XML_ELEMENT_NODE || xmlStrcasecmp(p->name, BAD_CAST (legacy ? "menu_item" : "grid-icon")))
            continue;
        xmlChar *id = xmlGetProp(p, BAD_CAST (legacy ? "item_id" : "id"));
        if (!id)
            continue;
        for (int i = 0; i < 9; i++) {
            if ((style.mask & (1u<<i)) || strcasecmp((char *)id,ids[i]))continue;
            int still=image_attr(p, legacy ? "grid_view_icon" : NULL,(unsigned char *)style.icons[i],1);
            read_focus(p,i,legacy);
            if(!still && focus.count[i]){
                for(int y=0;y<50;y++)for(int x=0;x<50;x++)
                    memcpy(style.icons[i][y][x],frames[i][0].rgba[y*58/50][x*58/50],4);
            }
            if(still||focus.count[i])style.mask|=1u<<i;
        }
        xmlFree(id);
    }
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
    // Series 40 names xml30.dtd. Never load a DTD or allow internal entity definitions.
    if (!root || doc->extSubset || (doc->intSubset && doc->intSubset->children) ||
        xmlStrcasecmp(root->name, BAD_CAST "theme")) {
        xmlFreeDoc(doc);
        free(zipbuf);
        return 1;
    }
    static unsigned char wall[320 * 240 * 3], menu[sizeof wall];
    unsigned accent = 0x92e9ff;
    int home = 0, back = 0;
    xmlNode *descriptor = child(root, "descriptor");
    xmlNode *screens = child(descriptor, "screens"), *idle = child(screens, "idle");
    xmlNode *app = child(screens, "menu-app"), *grid = child(child(app, "menu"), "grid-menu");
    if (screens) {
        home = theme_image(child(child(idle, "wallpaper"), "image"), wall, 0);
        if (!home)
            home = theme_image(child(child(idle, "screensaver"), "image"), wall, 0);
        back = theme_image(child(grid, "background"), menu, 0);
        if (!back)
            back = theme_image(child(child(child(descriptor, "toolbox"), "list"), "background"),
                               menu, 0);
        style.magic = NTH_V3_MAGIC;
        style.ink = color(child(child(grid, "unselected"), "font"), 0xffffff);
        style.title = color(child(child(app, "header"), "font"), style.ink);
        accent = color(child(child(grid, "selected"), "background"), style.title);
        read_icons(grid, 0);
    } else {
        // S40 2.0 stores filenames and colors as attributes on top-level elements.
        xmlNode *bg = child(root, "background"), *colors = child(root, "colors");
        home = image_attr(child(root, "wallpaper"), "main_display_graphics", wall, 0);
        if (!home)
            home = image_attr(bg, "main_default_bg", wall, 0);
        back = image_attr(bg, "grid_menu_bg", menu, 0);
        if (!back)
            back = image_attr(bg, "main_default_bg", menu, 0);
        read_icons(root, 1);
        if (colors || style.mask || home || back) {
            style.magic = NTH_V3_MAGIC;
            style.ink = color_attr(colors, "grid_menu_font_color",
                                   color_attr(colors, "menu_font_color", 0xffffff));
            style.title = color_attr(colors, "header_font_color", style.ink);
            accent = color_attr(colors, "calendar_highlight_color", style.title);
        }
    }
    if (!home)
        home = theme_image(child(root, "wallpaper"), wall, 0);
    if (!back)
        back = theme_image(child(root, "background"), menu, 0);
    if (!back)
        back = theme_image(child(root, "menu_background"), menu, 0);
    accent = color(child(root, "colorscheme"), color(child(root, "colour_scheme"), accent));
    xmlFreeDoc(doc);
    free(zipbuf);
    if (!home && !back)
        return 1;
    if (!home)
        memcpy(wall, menu, sizeof wall);
    if (!back)
        memcpy(menu, wall, sizeof menu);
    if (fwrite(&accent, 4, 1, stdout) != 1 || fwrite(wall, sizeof wall, 1, stdout) != 1 ||
        fwrite(menu, sizeof menu, 1, stdout) != 1 ||
        (style.magic && fwrite(&style, sizeof style, 1, stdout) != 1) || !write_focus() || fflush(stdout))
        return 1;
    return 0;
}
