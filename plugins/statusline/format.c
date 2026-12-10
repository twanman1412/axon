#include "format.h"

#include <stdio.h>
#include <string.h>

size_t statusline_format(char *out, size_t cap, const char *path, size_t line, size_t col) {
    if (cap == 0)
        return 0;
    const char *name = "[No Name]";
    if (path) {
        const char *slash = strrchr(path, '/');
        name = slash ? slash + 1 : path;
    }
    int n = snprintf(out, cap, "%s  %zu:%zu", name, line + 1, col + 1);
    if (n < 0) {
        out[0] = '\0';
        return 0;
    }
    return (size_t)n >= cap ? cap - 1 : (size_t)n;
}

size_t statusline_codepoint_col(const char *utf8, size_t len, size_t byte_col) {
    size_t end = byte_col < len ? byte_col : len;
    size_t count = 0;
    for (size_t i = 0; i < end; i++)
        if (((unsigned char)utf8[i] & 0xC0) != 0x80)
            count++;
    return count;
}
