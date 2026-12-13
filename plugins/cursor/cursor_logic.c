#include "cursor_logic.h"

static int is_cont(char c) { return ((unsigned char)c & 0xC0) == 0x80; }

/* Length of the line without a trailing \r. */
static size_t eff_len(struct axon_line l) {
    return (l.len > 0 && l.utf8[l.len - 1] == '\r') ? l.len - 1 : l.len;
}

/* Number of codepoints in the line (trailing \r excluded). */
static size_t cp_count(struct axon_line l) {
    size_t n = 0, e = eff_len(l);
    for (size_t i = 0; i < e; i++)
        if (!is_cont(l.utf8[i])) n++;
    return n;
}

/* Highest codepoint index the cursor may take on line l. */
static size_t last_index(const struct cursor_state *s, struct axon_line l) {
    size_t n = cp_count(l);
    return s->past_end ? n : (n ? n - 1 : 0);
}

/* Byte offset of the idx-th codepoint; the line end (before a \r) past the last. */
static size_t byte_of_index(struct axon_line l, size_t idx) {
    size_t e = eff_len(l), n = 0;
    for (size_t i = 0; i < e; i++) {
        if (is_cont(l.utf8[i])) continue;
        if (n == idx) return i;
        n++;
    }
    return e;
}

static size_t clamp_line(const struct axon_buffer_v1 *b, void *bself, axon_buffer_id id,
                         int64_t line) {
    size_t count = b->line_count(bself, id);
    if (count == 0) return 0;
    if (line < 0) return 0;
    return (uint64_t)line >= count ? count - 1 : (size_t)line;
}

size_t cursor_codepoint_index(const char *s, size_t len, size_t byte_col) {
    size_t n = 0;
    if (byte_col > len) byte_col = len;
    for (size_t i = 0; i < byte_col; i++)
        if (!is_cont(s[i])) n++;
    return n;
}

void cursor_move(struct cursor_state *s, const struct axon_buffer_v1 *b, void *bself,
                 axon_buffer_id id, int64_t dl, int64_t dc) {
    struct axon_line l = b->line(bself, id, s->pos.line);
    size_t idx = cursor_codepoint_index(l.utf8, eff_len(l), s->pos.col);

    if (dl != 0) {
        uint64_t cur = s->pos.line;
        int64_t target;
        if (dl < 0)
            target = (uint64_t)(-(dl + 1)) + 1 > cur ? 0 : (int64_t)cur + dl;
        else
            target = cur > (uint64_t)INT64_MAX - (uint64_t)dl ? INT64_MAX : (int64_t)cur + dl;
        s->pos.line = clamp_line(b, bself, id, target);
        l = b->line(bself, id, s->pos.line);
        size_t last = last_index(s, l);
        idx = s->want < last ? s->want : last;
    } else {
        size_t last = last_index(s, l);
        if (idx > last) idx = last;
    }

    if (dc != 0) {
        size_t last = last_index(s, l);
        if (dc < 0) {
            uint64_t mag = (uint64_t)0 - (uint64_t)dc;
            idx = mag > idx ? 0 : idx - (size_t)mag;
        } else
            idx = (uint64_t)dc > last - idx ? last : idx + (size_t)dc;
        s->want = idx;
    }
    s->pos.col = byte_of_index(l, idx);
}

void cursor_set(struct cursor_state *s, const struct axon_buffer_v1 *b, void *bself,
                axon_buffer_id id, axon_pos p) {
    size_t count = b->line_count(bself, id);
    s->pos.line = p.line >= count ? (count ? count - 1 : 0) : p.line;
    struct axon_line l = b->line(bself, id, s->pos.line);
    size_t last = last_index(s, l);
    size_t col = p.col > eff_len(l) ? eff_len(l) : p.col;
    while (col > 0 && col < eff_len(l) && is_cont(l.utf8[col])) col--; /* start of the codepoint */
    size_t idx = cursor_codepoint_index(l.utf8, eff_len(l), col);
    if (idx > last) idx = last;
    s->pos.col = byte_of_index(l, idx);
    s->want = idx;
}

static int pos_cmp(axon_pos a, axon_pos b) {
    if (a.line != b.line) return a.line < b.line ? -1 : 1;
    return a.col < b.col ? -1 : a.col > b.col;
}

axon_pos cursor_shift(axon_pos p, const struct axon_buffer_change *c) {
    if (pos_cmp(p, c->from) <= 0 && pos_cmp(p, c->old_to) < 0) return p; /* before */
    if (pos_cmp(p, c->old_to) < 0) return c->from;                       /* inside */
    axon_pos r = {p.line - c->old_to.line + c->new_to.line, p.col};
    if (p.line == c->old_to.line) r.col = p.col - c->old_to.col + c->new_to.col;
    return r;
}

size_t cursor_scroll(size_t top, uint32_t height, size_t line) {
    if (height == 0) return top;
    if (line < top) return line;
    if (line >= top + height) return line - height + 1;
    return top;
}
