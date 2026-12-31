// Fixed 240x320 software renderer. Colours in the scene are 0xRRGGBB.
#include "art.h"
#define W 240
#define H 320
#define WHITE 0xffffff
#define INK 0x001d50
#define NAVY 0x001636
static unsigned fb[H][W], paper[H][W];
static int theme, background = -1;
#define SE (theme == 3)
static unsigned mix(unsigned, unsigned, int);
static void se_paper(void) {
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            unsigned c = 0x030615;
            for (int n = 0; n < 10; n++) {
                int u = x - (37 + 17 * n) - (y - 144) * (n % 3 - 1) / 22;
                int v = y - (90 + (n * 79) % 130) + u * (n % 2 ? 1 : -1);
                int f = 255 - (v * v) / 70;
                int w = 3 + n % 5;
                if (f > 0 && u * u < w * w * 16) {
                    int a = f * w * w / (w * w + u * u * 2);
                    c = mix(c, n % 3 == 0 ? 0x4038fd : n % 3 == 1 ? 0x806aff : 0x9d37f2, a * 3 / 4);
                    if (u == 0)
                        c = mix(c, 0xb6dbff, f / 2);
                }
            }
            paper[y][x] = c;
        }
}
static unsigned mix(unsigned a, unsigned b, int t) {
    if (t <= 0)
        return a;
    if (t >= 255)
        return b;
    unsigned v = 256 - t;
    return ((((a & 0xff00ff) * v + (b & 0xff00ff) * t) >> 8) & 0xff00ff) |
           ((((a & 0xff00) * v + (b & 0xff00) * t) >> 8) & 0xff00);
}
static void dot(int x, int y, unsigned c, int alpha) {
    if ((unsigned)x < W && (unsigned)y < H)
        fb[y][x] = mix(fb[y][x], c, alpha);
}
static void box(int x, int y, int w, int h, unsigned c, int a) {
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++)
            dot(x + i, y + j, c, a);
}
#include "nth-format.h"
#ifndef NTH_FILE
#define NTH_FILE "/run/phone/.theme.rgb"
#endif
static struct nth_style nth;
static unsigned nth_grid[H][W];
static int nth_v3(void) {return theme == 4 && nth.magic == NTH_V3_MAGIC;}
static unsigned nth_menu[H][W], nth_accent;
static struct nth_frame *nth_frames;
static unsigned nth_first[10];
static int focus_header(FILE *f,struct nth_focus_header *h){
    if(fread(h,sizeof *h,1,f)!=1 || h->magic!=NTH_FOCUS_MAGIC)return 0;
    int total=0;
    for(int i=0;i<9;i++){
        if(h->count[i]>NTH_FOCUS_LIMIT)return 0;
        total+=h->count[i];
    }
    return total;
}
static int nth_cache_valid(int fd,off_t bytes){
    if(bytes==NTH_BASE_BYTES || bytes==NTH_CACHE_BYTES)return 1;
    struct nth_focus_header h;
    int copy=dup(fd);
    if(copy<0)return 0;
    FILE *f=fdopen(copy,"rb");
    if(!f){close(copy);return 0;}
    int n=fseek(f,NTH_CACHE_BYTES,SEEK_SET)?0:focus_header(f,&h);
    fclose(f);
    return n>0 && bytes==(off_t)NTH_FOCUS_BYTES(n);
}
static void load_focus(FILE *f){
    struct nth_focus_header h;
    int total=focus_header(f,&h);
    if(!total)return;
    struct nth_frame *p=calloc(total,sizeof *p);
    if(!p)return;
    if(fread(p,sizeof *p,total,f)!=(size_t)total){free(p);return;}
    for(int i=0;i<total;i++)if(p[i].ms<20||p[i].ms>1000){free(p);return;}
    nth_frames=p;
    for(int i=0;i<9;i++)nth_first[i+1]=nth_first[i]+h.count[i];
}
static int load_nth(void) {
    free(nth_frames);nth_frames=NULL;memset(nth_first,0,sizeof nth_first);
    FILE *f=fopen(NTH_FILE,"rb");
    if (!f) return 0;
    memset(&nth,0,sizeof nth);
    unsigned char row[W*3];
    int ok=fread(&nth_accent,sizeof nth_accent,1,f)==1;
    for (int i=0;i<2 && ok;i++)
        for (int y=0;y<H;y++) {
            if (fread(row,sizeof row,1,f)!=1) { ok=0; break; }
            for (int x=0;x<W;x++) {
                unsigned c=(row[3*x]<<16)|(row[3*x+1]<<8)|row[3*x+2];
                if (i) {nth_grid[y][x]=c; nth_menu[y][x]=mix(c,0,100);}
                else paper[y][x]=c;
            }
        }
    if (ok && fread(&nth,sizeof nth,1,f)!=1) memset(&nth,0,sizeof nth);
    if(ok && nth.magic==NTH_V3_MAGIC)load_focus(f);
    fclose(f);
    return ok;
}
static void theme_paper(void) {
    if(theme!=4 && nth_frames){free(nth_frames);nth_frames=NULL;memset(nth_first,0,sizeof nth_first);}
    if (theme==4) {
        if (!load_nth()) theme=0;
        else if (background<0 || background==4) return;
    }
    int color = background < 0 || background==4 ? theme : background;
    if (color == 3) {
        se_paper();
        return;
    }
    // Top highlight, cobalt centre, turquoise horizon and soft white foot.
    static const int stops[] = {0, 22, 55, 143, 249, 295, 319};
    static const unsigned palette[][7] = {
        {0x67ceff, 0x134fd1, 0x0639c0, 0x117ee8, 0x29cafa, 0x9fe5fd, 0xf4faff},
        {0xa8ead8, 0x228982, 0x056471, 0x109798, 0x33c6b2, 0xa0e7dc, 0xf1fffa},
        {0xdabaff, 0x6d42cd, 0x41269e, 0x764dce, 0xbd87eb, 0xe4cafa, 0xfffaff}};
    static const int spots[][4] = {{70, 73, 37, 5},    {156, 95, 25, 5},   {106, 108, 41, 9},
                                   {210, 128, 45, 17}, {176, 143, 46, 15}, {43, 178, 66, 23},
                                   {99, 224, 84, 38},  {224, 261, 53, 24}};
    const unsigned *p = palette[color];
    for (int y = 0, k = 1; y < H; y++) {
        if (y > stops[k])
            k++;
        unsigned c = mix(p[k - 1], p[k], (y - stops[k - 1]) * 255 / (stops[k] - stops[k - 1]));
        for (int x = 0; x < W; x++) {
            unsigned q = mix(c, 0x002275, (x - 115) * (x - 115) / 700);
            for (size_t i = 0; i < sizeof(spots) / sizeof(*spots); i++) {
                const int *s = spots[i];
                int dx = (x - s[0]) * 100 / s[2], dy = (y - s[1]) * 100 / s[3];
                int l = dx * dx + dy * dy;
                if (l < 10500)
                    q = mix(q, 0xbcecff, l < 9300 ? 31 : (10500 - l) * 31 / 1200);
            }
            paper[y][x] = q;
        }
    }
}
static void selection(int x, int y, int w, int h, int grid) {
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            int dx = i < w / 2 ? i : w - 1 - i, dy = j < h / 2 ? j : h - 1 - j;
            if (dx < 4 && dy < 4 && (4 - dx) * (4 - dx) + (4 - dy) * (4 - dy) > 18)
                continue;
            if (grid && nth_v3()) {
                unsigned c=mix(nth_accent,WHITE,190-j*80/h);
                dot(x+i,y+j,dx<2||dy<2 ? nth_accent : c,240);
                continue;
            }
            unsigned c = mix(0xf6ffff, theme==4 ? mix(nth_accent, WHITE, 130) : 0x92e9ff, j*255/h);
            dot(x + i, y + j, c, !dx || !dy ? 223 : (grid ? 140 : 230) - i * 64 / w);
        }
}
static void sprite(const unsigned char *s, int cx, int cy, int n) {
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++, s += 4)
            if (s[3])
                dot(cx + x - n / 2, cy + y - n / 2, (s[0] << 16) | (s[1] << 8) | s[2], s[3]);
}
static void icon(int idx, int cx, int cy, int n) {
    const unsigned char *atlas = n == 28 ? icons28 : n == 54 ? icons54 : icons64;
    sprite(atlas + idx * n * n * 4, cx, cy, n);
}
static void menu_icon(int idx,int cx,int cy,int n) {
    if (!nth_v3() || idx<0 || idx>=9 || !(nth.mask & (1u<<idx))) {
        icon(idx,cx,cy,n);
        return;
    }
    int size=n==64?56:n==54?50:n;
    for(int y=0;y<size;y++) for(int x=0;x<size;x++) {
        const unsigned char *p=nth.icons[idx][y*50/size][x*50/size];
        if(p[3]) dot(cx+x-size/2,cy+y-size/2,(p[0]<<16)|(p[1]<<8)|p[2],p[3]);
    }
}
static const struct glyph *glyph(int f, const char **pp) {
    const unsigned char *s = (const unsigned char *)*pp;
    unsigned c = *s++;
    if (c >= 192) {
        int rem = c < 224 ? 1 : c < 240 ? 2 : 3;
        c &= (1u << (6 - rem)) - 1;
        while (rem-- && (*s & 192) == 128)
            c = (c << 6) | (*s++ & 63);
    }
    *pp = (const char *)s;
    int index = '?' - 32;
    if (c >= 32 && c < 127)
        index = c - 32;
    else if (c >= 1040 && c <= 1103)
        index = 95 + c - 1040;
    else {
        const unsigned codes[] = {1025, 1105, 8230, 215, 247, 8722, 8592, 8594, 176, 8593, 8595, 183, 1028, 1108, 1030, 1110, 1031, 1111, 1168, 1169, 8217, 8212, 171, 187};
        for (unsigned i = 0; i < sizeof(codes) / sizeof(*codes); i++)
            if (c == codes[i])
                index = 159 + i;
    }
    return &atlas[f + (SE ? 5 : 0)][index];
}
static int width(int f, const char *s) {
    int n = 0;
    while (*s)
        n += glyph(f, &s)->advance;
    return n;
}
static void text(int x, int y, int f, unsigned col, const char *s) {
    while (*s) {
        const struct glyph *g = glyph(f, &s);
        const unsigned char *a = glyphs + g->start;
        for (int j = 0; j < g->h; j++)
            for (int i = 0; i < g->w; i++, a++)
                if (*a)
                    dot(x + i, y + g->y + j, col, *a);
        x += g->advance;
    }
}
static void center(int x, int y, int f, unsigned c, const char *s) {
    text(x - width(f, s) / 2, y, f, c, s);
}
static void right(int x, int y, int f, unsigned c, const char *s) {
    text(x - width(f, s), y, f, c, s);
}
static void soft(const char *l, const char *ok, const char *r) {
    if (SE) {
        for (int j = 0; j < 30; j++)
            box(0, 290 + j, 240, 1, mix(0x2d475b, 0x03070b, j * 10), 243);
        box(0, 290, 240, 1, 0x92c4e7, 210);
        text(4, 312, 1, 0xe0f3ff, l);
        center(120, 312, 1, WHITE, ok);
        right(236, 312, 1, 0xe0f3ff, r);
        return;
    }
    if (nth_v3()) {
        box(0,290,240,30,mix(nth.title,0,105),245);
        box(0,290,240,1,WHITE,120);
        text(4,312,1,WHITE,l);
        center(120,312,1,WHITE,ok);
        right(236,312,1,WHITE,r);
        return;
    }
    if (theme==4) box(0,291,240,29,mix(nth_accent,WHITE,180),245);
    box(0, 291, 240, 1, WHITE, 120);
    text(3, 314, 1, NAVY, l);
    center(120, 314, width(3, ok) > 82 ? 2 : 3, NAVY, ok);
    right(237, 314, 1, NAVY, r);
}
static void wrap(const char *s, int y, int f, int maxw, int last, unsigned c) {
    while (*s && y <= last) {
        const char *b = s;
        const char *space = NULL;
        int w = 0;
        while (*s && *s != '\n') {
            const char *p = s;
            w += glyph(f, &p)->advance;
            if (w > maxw && s != b) {
                if (*s != ' ' && space && space > b) s = space;
                break;
            }
            if (*s == ' ') space = s;
            s = p;
        }
        char line[256];
        int n = s - b;
        if (n > 255)
            n = 255;
        memcpy(line, b, n);
        line[n] = 0;
        text(12, y, f, c, line);
        while (*s == ' ') s++;
        if (*s == '\n')
            s++;
        y += 21;
    }
}
