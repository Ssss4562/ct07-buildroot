#include <grp.h>
#include <sys/resource.h>
#include <unistd.h>
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_ONLY_BMP
#define STBI_ONLY_GIF
#define STBI_MAX_DIMENSIONS 8192
#define STB_IMAGE_IMPLEMENTATION
#include "../vendor/stb_image.h"
#include "nth.h"
int main(int argc, char **argv) {
    int w, h, n;
    struct rlimit mem = {96 << 20, 96 << 20};
    if (setrlimit(RLIMIT_AS, &mem) < 0)
        return 1;
    if (!getuid() && (setgroups(0, NULL) || setgid(65534) || setuid(65534)))
        return 1;
    alarm(5);
    if (argc == 2 && !strcmp(argv[1], "--nth"))
        return nth();
    unsigned char *p = stbi_load_from_file(stdin, &w, &h, &n, 3);
    if (!p || w < 1 || h < 1)
        return 1;
    int large = argc == 2 && !strcmp(argv[1], "--large");
    int thumb = large || (argc == 2 && !strcmp(argv[1], "--web"));
    int width = thumb ? 224 : 240, height = large ? 231 : thumb ? 105 : 320;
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
