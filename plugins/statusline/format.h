#ifndef AXON_STATUSLINE_FORMAT_H
#define AXON_STATUSLINE_FORMAT_H

#include <stddef.h>

/* "<MODE>  <basename>  <line+1>:<col+1>"; the mode is upper-cased and left out
 * (with its separator) when NULL or empty; NULL path -> "[No Name]". Writes at
 * most cap-1 bytes plus a NUL and returns the number of bytes written (excluding
 * the NUL). */
size_t statusline_format(char *out, size_t cap, const char *mode, const char *path, size_t line,
                         size_t col);

/* Number of codepoints (UTF-8 lead bytes) before byte_col, bounded by len. */
size_t statusline_codepoint_col(const char *utf8, size_t len, size_t byte_col);

#endif
