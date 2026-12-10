#include "format.h"

#include <stdio.h>
#include <string.h>

/* U+2502 BOX DRAWINGS LIGHT VERTICAL: one column wide, three bytes of UTF-8. */
static const char SEP[] = "\u2502";
#define SEP_LEN (sizeof SEP - 1)

size_t linenumbers_format(char *out, size_t cap, size_t line, size_t cursor_line,
                          uint32_t width, bool relative) {
    if (cap == 0)
        return 0;
    if (width == 0 || cap <= width - 1 + SEP_LEN) {
        out[0] = '\0';
        return 0;
    }

    size_t num;
    if (relative)
        num = line > cursor_line ? line - cursor_line : cursor_line - line;
    else
        num = line + 1;

    char digits[24];
    int nd = snprintf(digits, sizeof digits, "%zu", num);
    size_t room = width - 1; /* the last column is the separator */
    const char *d = digits;
    if ((size_t)nd > room) {
        d += (size_t)nd - room; /* too wide: keep the last digits */
        nd = (int)room;
    }

    memset(out, ' ', room - (size_t)nd);
    memcpy(out + room - (size_t)nd, d, (size_t)nd);
    memcpy(out + room, SEP, SEP_LEN);
    out[room + SEP_LEN] = '\0';
    return room + SEP_LEN;
}
