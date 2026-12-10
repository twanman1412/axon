#define _XOPEN_SOURCE 700 /* wcwidth */
#include "kernel.h"

#include "axon/buffer.h"

#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define TAB_WIDTH 8

struct view {
    struct registry *reg;
    size_t top;
    uint32_t rows, cols;
    axon_pos cursor;
    bool has_cursor;
    char *tmp; /* expanded line */
    size_t tmpcap;
};

struct view *view_new(struct registry *r) {
    struct view *v = calloc(1, sizeof *v);
    if (v)
        v->reg = r;
    return v;
}

void view_free(struct view *v) {
    if (!v)
        return;
    free(v->tmp);
    free(v);
}

void view_set_size(struct view *v, uint32_t rows, uint32_t cols) {
    v->rows = rows;
    v->cols = cols;
}

/* ---- text measurement (matches grid.c: controls and unknowns take 1 column) ---- */

static uint32_t decode(const unsigned char *s, size_t len, size_t *used) {
    unsigned c = s[0];
    *used = 1;
    if (c < 0x80)
        return c;
    size_t need;
    uint32_t cp, min;
    if (c >= 0xC2 && c <= 0xDF)
        need = 1, cp = c & 0x1F, min = 0x80;
    else if (c >= 0xE0 && c <= 0xEF)
        need = 2, cp = c & 0x0F, min = 0x800;
    else if (c >= 0xF0 && c <= 0xF4)
        need = 3, cp = c & 0x07, min = 0x10000;
    else
        return 0xFFFD;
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

static uint32_t cp_width(uint32_t cp) {
    if (cp < 0x20 || (cp >= 0x7F && cp < 0xA0))
        return 1;
    int w = wcwidth((wchar_t)cp);
    if (w < 0)
        return 1;
    return w > 2 ? 2 : (uint32_t)w;
}

/* The line without one trailing '\r'. */
static struct axon_line get_line(const struct axon_service_ref *buf, size_t n) {
    const struct axon_buffer_v1 *vt = buf->vtable;
    struct axon_line l = vt->line(buf->self, vt->current(buf->self), n);
    if (l.len > 0 && l.utf8[l.len - 1] == '\r')
        l.len--;
    return l;
}

/* Display column at byte offset `byte` (clamped to the line end). */
static size_t display_col(struct axon_line l, size_t byte) {
    size_t col = 0, i = 0;
    if (byte > l.len)
        byte = l.len;
    while (i < byte) {
        if (l.utf8[i] == '\t') {
            col += TAB_WIDTH - col % TAB_WIDTH;
            i++;
            continue;
        }
        size_t used;
        uint32_t cp = decode((const unsigned char *)l.utf8 + i, l.len - i, &used);
        col += cp_width(cp);
        i += used;
    }
    return col;
}

static bool reserve(struct view *v, size_t n) {
    if (n <= v->tmpcap)
        return true;
    size_t cap = v->tmpcap ? v->tmpcap : 256;
    while (cap < n)
        cap *= 2;
    char *p = realloc(v->tmp, cap);
    if (!p)
        return false;
    v->tmp = p;
    v->tmpcap = cap;
    return true;
}

/* Expands tabs and stops at the width; returns the byte length in v->tmp. */
static size_t expand(struct view *v, struct axon_line l) {
    size_t out = 0, i = 0;
    uint32_t col = 0;
    while (i < l.len && col < v->cols) {
        if (l.utf8[i] == '\t') {
            uint32_t n = TAB_WIDTH - col % TAB_WIDTH;
            if (n > v->cols - col)
                n = v->cols - col;
            if (!reserve(v, out + n))
                return out;
            memset(v->tmp + out, ' ', n);
            out += n;
            col += n;
            i++;
            continue;
        }
        size_t used;
        uint32_t cp = decode((const unsigned char *)l.utf8 + i, l.len - i, &used);
        uint32_t w = cp_width(cp);
        if (w > v->cols - col)
            break;
        if (!reserve(v, out + used))
            return out;
        memcpy(v->tmp + out, l.utf8 + i, used);
        out += used;
        col += w;
        i += used;
    }
    return out;
}

/* ---- service ---- */

static const struct axon_service_ref *buffer_ref(struct view *v) {
    return reg_get(v->reg, AXON_BUFFER_SERVICE, AXON_BUFFER_MAJOR, 0);
}

static size_t line_count(const struct axon_service_ref *buf) {
    const struct axon_buffer_v1 *vt = buf->vtable;
    return vt->line_count(buf->self, vt->current(buf->self));
}

static size_t vt_top_line(void *self) {
    return ((struct view *)self)->top;
}

static void vt_set_top_line(void *self, size_t n) {
    struct view *v = self;
    const struct axon_service_ref *buf = buffer_ref(v);
    size_t count = buf ? line_count(buf) : 1;
    v->top = n < count ? n : (count ? count - 1 : 0);
}

static uint32_t vt_height(void *self) {
    return ((struct view *)self)->rows;
}

static uint32_t vt_width(void *self) {
    return ((struct view *)self)->cols;
}

static void vt_set_cursor(void *self, axon_pos pos) {
    struct view *v = self;
    v->cursor = pos;
    v->has_cursor = true;
}

static void vt_draw(void *self, const struct axon_host *h, axon_region main) {
    struct view *v = self;
    h->region_size(h, main, &v->rows, &v->cols);
    const struct axon_service_ref *buf = buffer_ref(v);
    if (!buf || v->rows == 0 || v->cols == 0)
        return;
    const struct axon_style style = {AXON_COLOR_DEFAULT, AXON_COLOR_DEFAULT, 0};
    size_t count = line_count(buf);
    for (uint32_t r = 0; r < v->rows && v->top + r < count; r++) {
        size_t n = expand(v, get_line(buf, v->top + r));
        if (n > 0)
            h->draw_text(h, main, r, 0, v->tmp, n, style);
    }
    if (v->has_cursor && v->cursor.line >= v->top && v->cursor.line - v->top < v->rows &&
        v->cursor.line < count) {
        size_t col = display_col(get_line(buf, v->cursor.line), v->cursor.col);
        if (col < v->cols)
            h->set_cursor(h, main, (uint32_t)(v->cursor.line - v->top), (uint32_t)col);
    }
}

const struct axon_view_v1 *view_vtable(void) {
    static const struct axon_view_v1 vt = {
        .size = sizeof(struct axon_view_v1),
        .top_line = vt_top_line,
        .set_top_line = vt_set_top_line,
        .height = vt_height,
        .width = vt_width,
        .set_cursor = vt_set_cursor,
        .draw = vt_draw,
    };
    return &vt;
}
