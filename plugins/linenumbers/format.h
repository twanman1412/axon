#ifndef AXON_LINENUMBERS_FORMAT_H
#define AXON_LINENUMBERS_FORMAT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* One gutter row for 0-based buffer line `line`: the number right-aligned in
 * width-1 columns followed by '│'. Absolute numbers are 1-based; relative ones
 * are the distance to `cursor_line` (0 on the cursor line). A number wider than
 * the gutter keeps its last digits. The result is `width` columns but more
 * bytes, since '│' is three bytes of UTF-8. Writes at most cap-1 bytes plus a NUL and
 * returns the number of bytes written (excluding the NUL). */
size_t linenumbers_format(char *out, size_t cap, size_t line, size_t cursor_line,
                          uint32_t width, bool relative);

#endif
