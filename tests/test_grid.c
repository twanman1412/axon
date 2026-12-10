#include "test.h"

#include <locale.h>
#include <stdlib.h>

#include "grid.h"

static const struct axon_style PLAIN = {AXON_COLOR_DEFAULT, AXON_COLOR_DEFAULT, 0};

static struct rect full(const struct grid *g)
{
    return (struct rect){0, 0, g->rows, g->cols};
}

static struct cell *at(struct grid *g, uint32_t r, uint32_t c)
{
    return &g->cells[(size_t)r * g->cols + c];
}

static void put(struct grid *g, const char *s, uint32_t row, uint32_t col, struct axon_style st)
{
    grid_text(g, full(g), row, col, s, strlen(s), st);
}

/* NUL-terminate the output so strstr works */
static void term(struct outbuf *o)
{
    out_puts(o, "");
    o->data[o->len] = 0;
}

TEST(grid_text_clipped)
{
    struct grid g = {0};
    grid_resize(&g, 2, 10);
    struct rect clip = {0, 0, 2, 3};
    CHECK_INT(grid_text(&g, clip, 0, 0, "hello", 5, PLAIN), 3);
    CHECK_INT(at(&g, 0, 0)->cp, 'h');
    CHECK_INT(at(&g, 0, 1)->cp, 'e');
    CHECK_INT(at(&g, 0, 2)->cp, 'l');
    CHECK_INT(at(&g, 0, 3)->cp, ' ');
    grid_free(&g);
}

TEST(grid_text_offset_clip)
{
    struct grid g = {0};
    grid_resize(&g, 6, 12);
    struct rect clip = {2, 5, 2, 4};
    CHECK_INT(grid_text(&g, clip, 0, 0, "ab", 2, PLAIN), 2);
    CHECK_INT(at(&g, 2, 5)->cp, 'a');
    CHECK_INT(at(&g, 2, 6)->cp, 'b');
    CHECK_INT(grid_text(&g, clip, 5, 0, "zz", 2, PLAIN), 0);
    CHECK_INT(at(&g, 2, 4)->cp, ' ');
    grid_free(&g);
}

TEST(grid_text_wide)
{
    struct grid g = {0};
    grid_resize(&g, 1, 6);
    CHECK_INT(grid_text(&g, full(&g), 0, 1, "\xe6\x97\xa5", 3, PLAIN), 2);
    CHECK_INT(at(&g, 0, 1)->cp, 0x65E5);
    CHECK_INT(at(&g, 0, 1)->width, 2);
    CHECK_INT(at(&g, 0, 2)->width, 0);
    grid_free(&g);
}

TEST(grid_text_wide_edge)
{
    struct grid g = {0};
    grid_resize(&g, 1, 6);
    struct rect clip = {0, 0, 1, 3};
    CHECK_INT(grid_text(&g, clip, 0, 2, "\xe6\x97\xa5", 3, PLAIN), 1);
    CHECK_INT(at(&g, 0, 2)->cp, ' ');
    CHECK_INT(at(&g, 0, 2)->width, 1);
    grid_free(&g);
}

TEST(grid_text_control)
{
    struct grid g = {0};
    grid_resize(&g, 1, 6);
    CHECK_INT(grid_text(&g, full(&g), 0, 0, "a\x01" "b", 3, PLAIN), 3);
    CHECK_INT(at(&g, 0, 0)->cp, 'a');
    CHECK_INT(at(&g, 0, 1)->cp, '?');
    CHECK_INT(at(&g, 0, 2)->cp, 'b');
    grid_free(&g);
}

TEST(grid_text_invalid_utf8)
{
    struct grid g = {0};
    grid_resize(&g, 1, 8);
    CHECK_INT(grid_text(&g, full(&g), 0, 0, "\xff", 1, PLAIN), 1);
    CHECK_INT(at(&g, 0, 0)->cp, 0xFFFD);
    CHECK_INT(at(&g, 0, 0)->width, 1);
    /* overlong "/" (C0 AF) and surrogate (ED A0 80): one U+FFFD per bad byte */
    CHECK_INT(grid_text(&g, full(&g), 0, 1, "\xc0\xaf", 2, PLAIN), 2);
    CHECK_INT(at(&g, 0, 1)->cp, 0xFFFD);
    CHECK_INT(at(&g, 0, 2)->cp, 0xFFFD);
    CHECK_INT(grid_text(&g, full(&g), 0, 3, "\xed\xa0\x80", 3, PLAIN), 3);
    CHECK_INT(at(&g, 0, 5)->cp, 0xFFFD);
    grid_free(&g);
}

TEST(grid_overwrite_wide_half)
{
    struct grid g = {0};
    grid_resize(&g, 1, 6);
    put(&g, "\xe6\x97\xa5", 0, 1, PLAIN);
    put(&g, "x", 0, 2, PLAIN); /* clobbers continuation: lead must become space */
    CHECK_INT(at(&g, 0, 1)->cp, ' ');
    CHECK_INT(at(&g, 0, 1)->width, 1);
    CHECK_INT(at(&g, 0, 2)->cp, 'x');
    grid_free(&g);
}

TEST(grid_diff_identical_empty)
{
    struct grid a = {0}, b = {0};
    grid_resize(&a, 3, 5);
    grid_resize(&b, 3, 5);
    struct outbuf o = {0};
    grid_diff(&a, &b, &o);
    CHECK_INT(o.len, 0);
    out_free(&o);
    grid_free(&a);
    grid_free(&b);
}

TEST(grid_diff_single_change)
{
    struct grid a = {0}, b = {0};
    grid_resize(&a, 5, 10);
    grid_resize(&b, 5, 10);
    put(&b, "X", 2, 3, PLAIN);
    struct outbuf o = {0};
    grid_diff(&a, &b, &o);
    CHECK_MEM(o.data, o.len, "\x1b[3;4H\x1b[0mX", strlen("\x1b[3;4H\x1b[0mX"));
    out_free(&o);
    grid_free(&a);
    grid_free(&b);
}

TEST(grid_diff_merges_small_gap)
{
    struct grid a = {0}, b = {0};
    grid_resize(&a, 1, 20);
    grid_resize(&b, 1, 20);
    put(&a, "1:1", 0, 10, PLAIN);
    put(&b, "3:2", 0, 10, PLAIN);
    struct outbuf o = {0};
    grid_diff(&a, &b, &o);
    term(&o);
    CHECK(strstr(o.data, "3:2") != NULL);
    out_free(&o);
    grid_free(&a);
    grid_free(&b);
}

TEST(grid_diff_far_runs_split)
{
    struct grid a = {0}, b = {0};
    grid_resize(&a, 1, 30);
    grid_resize(&b, 1, 30);
    put(&b, "A", 0, 0, PLAIN);
    put(&b, "B", 0, 20, PLAIN);
    struct outbuf o = {0};
    grid_diff(&a, &b, &o);
    const char *want = "\x1b[1;1H\x1b[0mA\x1b[1;21HB";
    CHECK_MEM(o.data, o.len, want, strlen(want));
    out_free(&o);
    grid_free(&a);
    grid_free(&b);
}

TEST(grid_diff_reverse_style)
{
    struct grid a = {0}, b = {0};
    grid_resize(&a, 1, 5);
    grid_resize(&b, 1, 5);
    struct axon_style rev = PLAIN;
    rev.attrs = AXON_ATTR_REVERSE;
    put(&b, "R", 0, 0, rev);
    struct outbuf o = {0};
    grid_diff(&a, &b, &o);
    term(&o);
    CHECK(strstr(o.data, "\x1b[0;7m") != NULL);
    out_free(&o);
    grid_free(&a);
    grid_free(&b);
}

TEST(grid_diff_colors)
{
    struct grid a = {0}, b = {0};
    grid_resize(&a, 1, 5);
    grid_resize(&b, 1, 5);
    struct axon_style st = {0x112233, 0xAABBCC, AXON_ATTR_BOLD | AXON_ATTR_ITALIC | AXON_ATTR_UNDERLINE};
    put(&b, "c", 0, 0, st);
    struct outbuf o = {0};
    grid_diff(&a, &b, &o);
    const char *want = "\x1b[1;1H\x1b[0;1;3;4;38;2;17;34;51;48;2;170;187;204mc";
    CHECK_MEM(o.data, o.len, want, strlen(want));
    out_free(&o);
    grid_free(&a);
    grid_free(&b);
}

TEST(grid_diff_wide_continuation)
{
    struct grid a = {0}, b = {0};
    grid_resize(&a, 1, 6);
    grid_resize(&b, 1, 6);
    put(&a, "\xe6\x97\xa5", 0, 1, PLAIN);
    put(&b, "\xe6\x97\xa5", 0, 1, PLAIN);
    at(&b, 0, 2)->style.fg = 0x010203; /* only the continuation differs */
    struct outbuf o = {0};
    grid_diff(&a, &b, &o);
    const char *want2 = "\x1b[1;2H\x1b[0m\xe6\x97\xa5";
    CHECK_MEM(o.data, o.len, want2, strlen(want2));
    out_free(&o);
    grid_free(&a);
    grid_free(&b);
}

TEST(grid_diff_size_mismatch_full)
{
    struct grid a = {0}, b = {0};
    grid_resize(&a, 2, 2);
    grid_resize(&b, 3, 3);
    put(&b, "abc", 0, 0, PLAIN);
    put(&b, "def", 1, 0, PLAIN);
    put(&b, "ghi", 2, 0, PLAIN);
    struct outbuf o = {0};
    grid_diff(&a, &b, &o);
    term(&o);
    CHECK(strstr(o.data, "abc") && strstr(o.data, "def") && strstr(o.data, "ghi"));
    CHECK(strstr(o.data, "\x1b[1;1H") && strstr(o.data, "\x1b[2;1H") && strstr(o.data, "\x1b[3;1H"));
    out_free(&o);

    struct outbuf o2 = {0};
    grid_diff(NULL, &b, &o2);
    CHECK(o2.len > 0);
    out_free(&o2);
    grid_free(&a);
    grid_free(&b);
}

int main(void)
{
    setlocale(LC_CTYPE, "C.UTF-8");
    RUN(grid_text_clipped);
    RUN(grid_text_offset_clip);
    RUN(grid_text_wide);
    RUN(grid_text_wide_edge);
    RUN(grid_text_control);
    RUN(grid_text_invalid_utf8);
    RUN(grid_overwrite_wide_half);
    RUN(grid_diff_identical_empty);
    RUN(grid_diff_single_change);
    RUN(grid_diff_merges_small_gap);
    RUN(grid_diff_far_runs_split);
    RUN(grid_diff_reverse_style);
    RUN(grid_diff_colors);
    RUN(grid_diff_wide_continuation);
    RUN(grid_diff_size_mismatch_full);
    return TEST_EXIT();
}
