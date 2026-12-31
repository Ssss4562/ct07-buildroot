#pragma once
#include <stddef.h>
#include <string.h>

// The source must be a C string. On overflow leave the destination unchanged:
// a partial phone number, path or URL would refer to a different target.
static inline int copy_text(char *dst, size_t capacity, const char *src) {
    size_t n = strlen(src);
    if (n >= capacity)
        return 0;
    memmove(dst, src, n + 1);
    return 1;
}
