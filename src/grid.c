#define _XOPEN_SOURCE 700 /* wcwidth */

#include "grid.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define GAP_MERGE 8 /* unchanged gaps shorter than this are rewritten, not skipped */

static const struct axon_style DEFAULT_STYLE = {AXON_COLOR_DEFAULT, AXON_COLOR_DEFAULT, 0};

/* ---- output buffer ---- */

/* Keeps data NUL-terminated (not counted in len) once anything was written. */
static void out_write(struct outbuf *o, const char *s, size_t n)
{
    if (o->len + n + 1 > o->cap) {
        size_t cap = o->cap ? o->cap : 256;
        while (cap < o->len + n + 1)
            cap *= 2;
        char *p = realloc(o->data, cap);
        if (!p)
            abort();
        o->data = p;
        o->cap = cap;
    }
    memcpy(o->data + o->len, s, n);
    o->len += n;
    o->data[o->len] = 0;
}

void out_puts(struct outbuf *o, const char *s)
{
    out_write(o, s, strlen(s));
}

void out_free(struct outbuf *o)
{
    free(o->data);
    *o = (struct outbuf){0};
}

static void out_printf_num(struct outbuf *o, const char *fmt, unsigned a, unsigned b)
{
    char tmp[48];
    int n = snprintf(tmp, sizeof tmp, fmt, a, b);
    out_write(o, tmp, (size_t)n);
}

static void out_utf8(struct outbuf *o, uint32_t cp)
{
    char b[4];
    size_t n;
    if (cp < 0x80) {
        b[0] = (char)cp;
        n = 1;
    } else if (cp < 0x800) {
        b[0] = (char)(0xC0 | (cp >> 6));
        b[1] = (char)(0x80 | (cp & 0x3F));
        n = 2;
    } else if (cp < 0x10000) {
        b[0] = (char)(0xE0 | (cp >> 12));
        b[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        b[2] = (char)(0x80 | (cp & 0x3F));
        n = 3;
    } else {
        b[0] = (char)(0xF0 | (cp >> 18));
        b[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        b[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        b[3] = (char)(0x80 | (cp & 0x3F));
        n = 4;
    }
    out_write(o, b, n);
}

/* ---- grid storage ---- */

static struct cell blank_cell(void)
{
    return (struct cell){' ', 1, DEFAULT_STYLE};
}

void grid_clear(struct grid *g)
{
    size_t n = (size_t)g->rows * g->cols;
    for (size_t i = 0; i < n; i++)
        g->cells[i] = blank_cell();
}

void grid_resize(struct grid *g, uint32_t rows, uint32_t cols)
{
    free(g->cells);
    g->cells = NULL;
    g->rows = rows;
    g->cols = cols;
    size_t n = (size_t)rows * cols;
    if (n == 0)
        return;
    g->cells = malloc(n * sizeof *g->cells);
    if (!g->cells)
        abort();
    grid_clear(g);
}

void grid_free(struct grid *g)
{
    free(g->cells);
    *g = (struct grid){0};
}

/* ---- drawing ---- */

/* Strict UTF-8 decode of one sequence; a bad byte yields U+FFFD consuming 1. */
static uint32_t decode(const unsigned char *s, size_t len, size_t *used)
{
    unsigned c = s[0];
    *used = 1;
    if (c < 0x80)
        return c;
    size_t need;
    uint32_t cp, min;
    if (c >= 0xC2 && c <= 0xDF) {
        need = 1, cp = c & 0x1F, min = 0x80;
    } else if (c >= 0xE0 && c <= 0xEF) {
        need = 2, cp = c & 0x0F, min = 0x800;
    } else if (c >= 0xF0 && c <= 0xF4) {
        need = 3, cp = c & 0x07, min = 0x10000;
    } else {
        return 0xFFFD;
    }
    if (len < need + 1)
        return 0xFFFD;
    for (size_t i = 1; i <= need; i++) {
        if ((s[i] & 0xC0) != 0x80)
            return 0xFFFD;
        cp = (cp << 6) | (s[i] & 0x3F);
    }
    if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
        return 0xFFFD;
    *used = need + 1;
    return cp;
}

/* Maps cp to the codepoint actually drawn; *w is its width (0 = draw nothing). */
static uint32_t sanitize(uint32_t cp, int *w)
{
    if (cp < 0x20 || (cp >= 0x7F && cp < 0xA0)) {
        *w = 1;
        return '?';
    }
    int cw = wcwidth((wchar_t)cp);
    if (cw < 0) {
        *w = 1;
        return '?';
    }
    *w = cw > 2 ? 2 : cw;
    return cp;
}

static struct cell *cell_at(struct grid *g, uint32_t r, uint32_t c)
{
    return &g->cells[(size_t)r * g->cols + c];
}

/* Writes one glyph of width 1 or 2 at (r,c); caller guarantees it fits in the grid.
 * Splitting an existing wide char turns its surviving half into a space. */
static void put_glyph(struct grid *g, uint32_t r, uint32_t c, uint32_t cp, int w,
                      struct axon_style s)
{
    for (int i = 0; i < w; i++) {
        struct cell *x = cell_at(g, r, c + (uint32_t)i);
        if (x->width == 0 && c + (uint32_t)i > 0)
            *cell_at(g, r, c + (uint32_t)i - 1) = (struct cell){' ', 1, DEFAULT_STYLE};
        if (x->width == 2 && c + (uint32_t)i + 1 < g->cols)
            *cell_at(g, r, c + (uint32_t)i + 1) = (struct cell){' ', 1, DEFAULT_STYLE};
    }
    *cell_at(g, r, c) = (struct cell){cp, (uint8_t)w, s};
    if (w == 2)
        *cell_at(g, r, c + 1) = (struct cell){0, 0, s};
}

/* Clip clamped to the grid. Returns false if empty. */
static bool clamp_clip(const struct grid *g, struct rect *c)
{
    if (c->row >= g->rows || c->col >= g->cols)
        return false;
    if (c->rows > g->rows - c->row)
        c->rows = g->rows - c->row;
    if (c->cols > g->cols - c->col)
        c->cols = g->cols - c->col;
    return c->rows > 0 && c->cols > 0;
}

/* Draws cp at clip-relative col on an already validated row; returns columns
 * consumed (a wide char that doesn't fit becomes a space), 0 if nothing fits. */
static uint32_t draw_one(struct grid *g, struct rect clip, uint32_t r, uint32_t col, uint32_t cp,
                         struct axon_style s)
{
    int w;
    cp = sanitize(cp, &w);
    if (w == 0)
        return 0;
    if (col >= clip.cols)
        return 0;
    if ((uint32_t)w > clip.cols - col) {
        put_glyph(g, r, clip.col + col, ' ', 1, s);
        return 1;
    }
    put_glyph(g, r, clip.col + col, cp, w, s);
    return (uint32_t)w;
}

uint32_t grid_text(struct grid *g, struct rect clip, uint32_t row, uint32_t col, const char *utf8,
                   size_t len, struct axon_style s)
{
    if (!clamp_clip(g, &clip) || row >= clip.rows)
        return 0;
    uint32_t written = 0;
    size_t i = 0;
    while (i < len && col < clip.cols) {
        size_t used;
        uint32_t cp = decode((const unsigned char *)utf8 + i, len - i, &used);
        i += used;
        uint32_t n = draw_one(g, clip, clip.row + row, col, cp, s);
        col += n;
        written += n;
    }
    return written;
}

void grid_fill(struct grid *g, struct rect clip, uint32_t row, uint32_t col, uint32_t rows,
               uint32_t cols, uint32_t cp, struct axon_style s)
{
    if (!clamp_clip(g, &clip))
        return;
    int w;
    sanitize(cp, &w);
    if (w == 0)
        cp = ' ';
    for (uint32_t r = row; r < clip.rows && r - row < rows; r++) {
        uint32_t c = col;
        uint32_t end = (cols > clip.cols || col > clip.cols - cols) ? clip.cols : col + cols;
        while (c < end) {
            uint32_t n = draw_one(g, (struct rect){clip.row, clip.col, clip.rows, end}, clip.row + r,
                                  c, cp, s);
            if (n == 0)
                break;
            c += n;
        }
    }
}

/* ---- diff ---- */

static bool style_eq(const struct axon_style *a, const struct axon_style *b)
{
    return a->fg == b->fg && a->bg == b->bg && a->attrs == b->attrs;
}

static bool cell_eq(const struct cell *a, const struct cell *b)
{
    return a->cp == b->cp && a->width == b->width && style_eq(&a->style, &b->style);
}

static void emit_sgr(struct outbuf *o, const struct axon_style *s)
{
    out_puts(o, "\x1b[0");
    if (s->attrs & AXON_ATTR_BOLD)
        out_puts(o, ";1");
    if (s->attrs & AXON_ATTR_ITALIC)
        out_puts(o, ";3");
    if (s->attrs & AXON_ATTR_UNDERLINE)
        out_puts(o, ";4");
    if (s->attrs & AXON_ATTR_REVERSE)
        out_puts(o, ";7");
    char tmp[40];
    if (s->fg != AXON_COLOR_DEFAULT) {
        int n = snprintf(tmp, sizeof tmp, ";38;2;%u;%u;%u", (s->fg >> 16) & 0xFF,
                         (s->fg >> 8) & 0xFF, s->fg & 0xFF);
        out_write(o, tmp, (size_t)n);
    }
    if (s->bg != AXON_COLOR_DEFAULT) {
        int n = snprintf(tmp, sizeof tmp, ";48;2;%u;%u;%u", (s->bg >> 16) & 0xFF,
                         (s->bg >> 8) & 0xFF, s->bg & 0xFF);
        out_write(o, tmp, (size_t)n);
    }
    out_puts(o, "m");
}

void grid_diff(const struct grid *front, const struct grid *back, struct outbuf *o)
{
    bool full = !front || front->rows != back->rows || front->cols != back->cols;
    struct axon_style last = DEFAULT_STYLE;
    bool have_last = false;
    uint32_t cols = back->cols;

    for (uint32_t r = 0; r < back->rows; r++) {
        const struct cell *b = back->cells + (size_t)r * cols;
        const struct cell *f = full ? NULL : front->cells + (size_t)r * cols;

        /* A changed continuation cell drags its lead cell into the run. */
        uint32_t c = 0;
        while (c < cols) {
            uint32_t start = c;
            while (start < cols && f && cell_eq(&f[start], &b[start]))
                start++;
            if (start >= cols)
                break;
            if (b[start].width == 0 && start > 0)
                start--;

            /* Extend to the last changed cell, bridging gaps < GAP_MERGE. */
            uint32_t end = start; /* inclusive */
            uint32_t scan = start + 1;
            uint32_t gap = 0;
            while (scan < cols) {
                if (!f || !cell_eq(&f[scan], &b[scan])) {
                    end = scan;
                    gap = 0;
                } else if (++gap >= GAP_MERGE) {
                    break;
                }
                scan++;
            }
            /* Don't cut a wide char in half at the end of the run. */
            if (b[end].width == 2 && end + 1 < cols)
                end++;

            out_printf_num(o, "\x1b[%u;%uH", r + 1, start + 1);
            for (uint32_t x = start; x <= end; x++) {
                if (b[x].width == 0)
                    continue;
                if (!have_last || !style_eq(&last, &b[x].style)) {
                    emit_sgr(o, &b[x].style);
                    last = b[x].style;
                    have_last = true;
                }
                out_utf8(o, b[x].cp);
            }
            c = end + 1;
        }
    }
}
