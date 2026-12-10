#ifndef AXON_GRID_H
#define AXON_GRID_H

#include <stddef.h>
#include <stdint.h>

#include "axon/axon.h"

struct rect {
    uint32_t row, col, rows, cols;
};

/* width 0 = right half of a wide char (its lead cell is the previous column) */
struct cell {
    uint32_t cp;
    uint8_t width;
    struct axon_style style;
};

struct grid {
    uint32_t rows, cols;
    struct cell *cells;
};

/* Contents are reset to spaces with the default style. */
void grid_resize(struct grid *g, uint32_t rows, uint32_t cols);
void grid_clear(struct grid *g);
void grid_free(struct grid *g);

/* row/col are relative to clip. Returns display columns written. */
uint32_t grid_text(struct grid *g, struct rect clip, uint32_t row, uint32_t col, const char *utf8,
                   size_t len, struct axon_style s);
void grid_fill(struct grid *g, struct rect clip, uint32_t row, uint32_t col, uint32_t rows,
               uint32_t cols, uint32_t cp, struct axon_style s);

struct outbuf {
    char *data;
    size_t len, cap;
};

void out_puts(struct outbuf *o, const char *s);
void out_free(struct outbuf *o);

/* Appends the escape sequences turning `front` into `back`. front NULL or of
 * a different size means a full redraw. Never touches the screen cursor
 * visibility. */
void grid_diff(const struct grid *front, const struct grid *back, struct outbuf *o);

#endif
