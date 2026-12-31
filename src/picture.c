#include <grp.h>
#include <sys/resource.h>
#include <unistd.h>
#include <sys/stat.h>
#include <webp/decode.h>
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_ONLY_BMP
#define STBI_ONLY_GIF
#define STBI_MAX_DIMENSIONS 8192
#define STB_IMAGE_IMPLEMENTATION
#include "../vendor/stb_image.h"
#include "nth.h"
// MAX may deliver WebP bytes under a JPEG name. Use the signature in
// the file and decode at the screen size to bound memory on the phone.
static unsigned char *load_picture(int *w, int *h, int width, int height) {
    struct stat st;
    if (fstat(STDIN_FILENO, &st)) return NULL;
    const size_t limit = 16u << 20;
    int regular = S_ISREG(st.st_mode);
    if (regular && (st.st_size < 1 || st.st_size > (off_t)limit)) return NULL;
    size_t size = regular ? (size_t)st.st_size : limit + 1;
    unsigned char *data = malloc(size);
    if (!data) return NULL;
    size_t n = fread(data, 1, size, stdin);
    unsigned char *p = NULL;
    if (ferror(stdin) || n > limit || (regular && n != size)) goto done;
    if (n < 12 || memcmp(data,"RIFF",4) || memcmp(data+8,"WEBP",4)) {
        p = stbi_load_from_memory(data, (int)n, w, h, NULL, 3);
        goto done;
    }
    WebPDecoderConfig cfg;
    if (!WebPInitDecoderConfig(&cfg) || WebPGetFeatures(data,n,&cfg.input) != VP8_STATUS_OK ||
        cfg.input.has_animation || cfg.input.width > STBI_MAX_DIMENSIONS ||
        cfg.input.height > STBI_MAX_DIMENSIONS) goto done;
    *w = cfg.input.width;
    *h = cfg.input.height;
    if (*w > width || *h > height) {
        if (*w * height >= *h * width) {
            *h = (*h * width + *w / 2) / *w;
            *w = width;
        } else {
            *w = (*w * height + *h / 2) / *h;
            *h = height;
        }
        cfg.options.use_scaling = 1;
        cfg.options.scaled_width = *w = *w ? *w : 1;
        cfg.options.scaled_height = *h = *h ? *h : 1;
    }
    size_t bytes = (size_t)*w * *h * 3;
    p = malloc(bytes);
    if (!p) goto done;
    cfg.output.colorspace = MODE_RGB;
    cfg.output.is_external_memory = 1;
    cfg.output.u.RGBA.rgba = p;
    cfg.output.u.RGBA.stride = *w * 3;
    cfg.output.u.RGBA.size = bytes;
    if (WebPDecode(data,n,&cfg) != VP8_STATUS_OK) {
        free(p);
        p = NULL;
    }
    WebPFreeDecBuffer(&cfg.output);
done:
    free(data);
    return p;
}

#include "wall-decode.h"
int main(int argc, char **argv) {
    int w, h;
    struct rlimit mem = {96 << 20, 96 << 20};
    if (setrlimit(RLIMIT_AS, &mem) < 0)
        return 1;
    if (!getuid() && (setgroups(0, NULL) || setgid(65534) || setuid(65534)))
        return 1;
    alarm(5);
    if (argc == 2 && !strcmp(argv[1], "--wallpaper")) return wall_decode(0);
    if (argc == 2 && !strcmp(argv[1], "--gallery")) return wall_decode(1);
    if (argc == 2 && !strcmp(argv[1], "--nth"))
        return nth();
    int large = argc == 2 && !strcmp(argv[1], "--large");
    int thumb = large || (argc == 2 && !strcmp(argv[1], "--web"));
    int width = thumb ? 224 : 240, height = large ? 231 : thumb ? 105 : 320;
    unsigned char *p = load_picture(&w,&h,width,height);
    if (!p || w < 1 || h < 1) return 1;
    int a = width, b = h * width / w;
    if (b > height) {
        a = w * height / h;
        b = height;
    }
    if (a < 1 || b < 1)
        return 1;
    if (thumb && w < a) {
        a = w;
        b = h;
    }
    unsigned char dst[320 * 240 * 3];
    memset(dst, thumb ? 247 : 0, sizeof dst);
    for (int y = 0; y < b; y++)
        for (int x = 0; x < a; x++)
            memcpy(dst + 3 * ((y + (height - b) / 2) * width + x + (width - a) / 2),
                   p + 3 * ((y * h / b) * w + x * w / a), 3);
    fwrite(dst, 1, width * height * 3, stdout);
    stbi_image_free(p);
    return 0;
}
