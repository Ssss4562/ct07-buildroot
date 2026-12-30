// Decode only bounded images in the already unprivileged decoder process.
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_MAX_DIMENSIONS 4096
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STB_IMAGE_IMPLEMENTATION
#include "../vendor/stb_image.h"

enum { ART_LIMIT = 6 << 20 };
static int art_fd = -1;
static int album_picture(const unsigned char *data, int size) {
    int w, h, channels;
    if (!data || size <= 0 || size > ART_LIMIT ||
        !stbi_info_from_memory(data, size, &w, &h, &channels) ||
        w <= 0 || h <= 0 || w > 4096 || h > 4096 || w*h > 9000000)
        return 0;
    unsigned char *rgb = stbi_load_from_memory(data, size, &w, &h, &channels, 3);
    if (!rgb) return 0;
    int side = w < h ? w : h;
    for (int y = 0; y < COVER_SIDE; y++) {
        for (int x = 0; x < COVER_SIDE; x++) {
            // Four taps per pixel to keep fine lettering legible on the small display.
            unsigned r = 0, g = 0, b = 0;
            for (int i = 0; i < 4; i++) {
                int u = (w-side)/2 + (x*4+1+2*(i&1))*side/(4*COVER_SIDE);
                int v = (h-side)/2 + (y*4+1+(i&2))*side/(4*COVER_SIDE);
                const unsigned char *p = rgb + 3*(v*w+u);
                r += p[0]; g += p[1]; b += p[2];
            }
            output.rgb[y*COVER_SIDE+x] = ((r >> 5) << 11) | ((g >> 4) << 5) | (b >> 5);
        }
    }
    stbi_image_free(rgb);
    return 1;
}
static int album_art(void) {
    int tried = 0;
    for (unsigned i = 0; fmt && i < fmt->nb_streams && tried < 3; i++) {
        AVStream *s = fmt->streams[i];
        if (!(s->disposition & AV_DISPOSITION_ATTACHED_PIC)) continue;
        tried++;
        if (album_picture(s->attached_pic.data, s->attached_pic.size)) return 1;
    }
    struct stat st;
    if (art_fd < 0 || fstat(art_fd, &st) || !S_ISREG(st.st_mode) ||
        st.st_size <= 0 || st.st_size > ART_LIMIT) return 0;
    unsigned char *data = malloc(st.st_size);
    int ok = data && pread(art_fd, data, st.st_size, 0) == st.st_size &&
             album_picture(data, st.st_size);
    free(data);
    return ok;
}
