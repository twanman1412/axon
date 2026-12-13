#include "test.h"

#include "cursor/cursor_logic.h"

static const char *const *g_lines;
static size_t g_count;

static axon_buffer_id f_current(void *self) { (void)self; return 1; }
static const char *f_path(void *self, axon_buffer_id id) { (void)self; (void)id; return NULL; }
static size_t f_line_count(void *self, axon_buffer_id id) { (void)self; (void)id; return g_count; }
static struct axon_line f_line(void *self, axon_buffer_id id, size_t n)
{
    (void)self; (void)id;
    if (n >= g_count) return (struct axon_line){"", 0};
    return (struct axon_line){g_lines[n], strlen(g_lines[n])};
}

static const struct axon_buffer_v1 fake = {
    .size = sizeof fake, .current = f_current, .path = f_path,
    .line_count = f_line_count, .line = f_line,
};

#define LINES(...)                                                             \
    static const char *const ls_[] = {__VA_ARGS__};                            \
    g_lines = ls_;                                                             \
    g_count = sizeof ls_ / sizeof ls_[0]

#define MOVE(s, dl, dc) cursor_move(&(s), &fake, NULL, 1, (dl), (dc))

TEST(cursor_clamp_down_at_end)
{
    LINES("a", "b", "c");
    struct cursor_state s = {0};
    MOVE(s, 10, 0);
    CHECK_INT(s.pos.line, 2);
    MOVE(s, 1, 0);
    CHECK_INT(s.pos.line, 2);
}

TEST(cursor_clamp_up_at_top)
{
    LINES("a", "b");
    struct cursor_state s = {.pos = {1, 0}, .want = 0};
    MOVE(s, -10, 0);
    CHECK_INT(s.pos.line, 0);
}

TEST(cursor_right_stops_at_last_char)
{
    LINES("abc");
    struct cursor_state s = {0};
    for (int i = 0; i < 10; i++) MOVE(s, 0, 1);
    CHECK_INT(s.pos.col, 2);
    MOVE(s, 0, -1);
    CHECK_INT(s.pos.col, 1);
    MOVE(s, 0, -100);
    CHECK_INT(s.pos.col, 0);
}

TEST(cursor_empty_line_col0)
{
    LINES("");
    struct cursor_state s = {0};
    MOVE(s, 0, 1);
    CHECK_INT(s.pos.col, 0);
    cursor_set(&s, &fake, NULL, 1, (axon_pos){5, 5});
    CHECK_INT(s.pos.line, 0);
    CHECK_INT(s.pos.col, 0);
}

TEST(cursor_want_column_preserved)
{
    LINES("abcdef", "", "abcdef");
    struct cursor_state s = {0};
    MOVE(s, 0, 4);
    CHECK_INT(s.pos.col, 4);
    MOVE(s, 1, 0);
    CHECK_INT(s.pos.col, 0);
    MOVE(s, 1, 0);
    CHECK_INT(s.pos.line, 2);
    CHECK_INT(s.pos.col, 4);
}

TEST(cursor_utf8_steps)
{
    LINES("\xc3\xa9 a");
    struct cursor_state s = {0};
    MOVE(s, 0, 1);
    CHECK_INT(s.pos.col, 2);
    MOVE(s, 0, 1);
    CHECK_INT(s.pos.col, 3);
    MOVE(s, 0, -1);
    MOVE(s, 0, -1);
    CHECK_INT(s.pos.col, 0);
    cursor_set(&s, &fake, NULL, 1, (axon_pos){0, 1}); /* mid-codepoint */
    CHECK_INT(s.pos.col, 0);
    CHECK_INT(s.want, 0);
    CHECK_INT(cursor_codepoint_index("\xc3\xa9 a", 4, 3), 2);
}

TEST(cursor_crlf_ignored)
{
    LINES("ab\r");
    struct cursor_state s = {0};
    for (int i = 0; i < 5; i++) MOVE(s, 0, 1);
    CHECK_INT(s.pos.col, 1);
}

/* A line that is a slice of a larger array: byte after it is a continuation byte. */
static const char slice_backing[] = {'a', 'b', 'c', (char)0x80, (char)0x80};
static struct axon_line slice_line(void *self, axon_buffer_id id, size_t n)
{
    (void)self; (void)id; (void)n;
    return (struct axon_line){slice_backing, 3};
}
TEST(cursor_set_end_of_unterminated_line)
{
    struct axon_buffer_v1 b = fake;
    b.line = slice_line;
    b.line_count = f_line_count;
    g_count = 1;
    struct cursor_state s = {0};
    cursor_set(&s, &b, NULL, 1, (axon_pos){0, 3});
    CHECK_INT(s.pos.col, 2);
    cursor_set(&s, &b, NULL, 1, (axon_pos){0, 99});
    CHECK_INT(s.pos.col, 2);
    cursor_move(&s, &b, NULL, 1, 0, -1);
    CHECK_INT(s.pos.col, 1);
}

TEST(cursor_set_clamps_and_sets_want)
{
    LINES("abcdef", "xy");
    struct cursor_state s = {0};
    cursor_set(&s, &fake, NULL, 1, (axon_pos){9, 9});
    CHECK_INT(s.pos.line, 1);
    CHECK_INT(s.pos.col, 1);
    CHECK_INT(s.want, 1);
}

TEST(cursor_diagonal_vertical_first)
{
    LINES("abcdef", "ab");
    struct cursor_state s = {0};
    MOVE(s, 1, 1);
    CHECK_INT(s.pos.line, 1);
    CHECK_INT(s.pos.col, 1);
}

TEST(cursor_scroll_down)
{
    CHECK_INT(cursor_scroll(0, 10, 9), 0);
    CHECK_INT(cursor_scroll(0, 10, 10), 1);
    CHECK_INT(cursor_scroll(5, 10, 20), 11);
}

TEST(cursor_scroll_up)
{
    CHECK_INT(cursor_scroll(5, 10, 3), 3);
    CHECK_INT(cursor_scroll(5, 10, 5), 5);
}

TEST(cursor_scroll_zero_height)
{
    CHECK_INT(cursor_scroll(7, 0, 100), 7);
    CHECK_INT(cursor_scroll(7, 0, 0), 7);
}

TEST(cursor_past_end)
{
    LINES("abc", "x\xc3\xa9", "", "de\r");
    struct cursor_state s = {.past_end = true};
    MOVE(s, 0, 10);
    CHECK_INT(s.pos.col, 3);          /* after 'c' */
    MOVE(s, 1, 0);
    CHECK_INT(s.pos.col, 3);          /* after "xé" (3 bytes, 2 chars) */
    MOVE(s, 1, 0);
    CHECK_INT(s.pos.col, 0);          /* empty line */
    MOVE(s, 1, 0);
    CHECK_INT(s.pos.col, 2);          /* before the \r */
    cursor_set(&s, &fake, NULL, 1, (axon_pos){0, 99});
    CHECK_INT(s.pos.col, 3);
    s.past_end = false;               /* turning it off re-clamps on the next set */
    cursor_set(&s, &fake, NULL, 1, s.pos);
    CHECK_INT(s.pos.col, 2);
}

#define SH(pl, pc, fl, fc, ol, oc, nl, nc)                                     \
    cursor_shift((axon_pos){pl, pc}, &(struct axon_buffer_change){             \
                     1, {fl, fc}, {ol, oc}, {nl, nc}})

TEST(cursor_shift_edits)
{
    axon_pos p;
    p = SH(0, 2, 0, 2, 0, 2, 0, 5); /* insert at the cursor: moves after it */
    CHECK_INT(p.line, 0); CHECK_INT(p.col, 5);
    p = SH(0, 1, 0, 2, 0, 2, 0, 5); /* insert after: stays */
    CHECK_INT(p.col, 1);
    p = SH(0, 4, 0, 2, 0, 2, 1, 1); /* newline before, same line */
    CHECK_INT(p.line, 1); CHECK_INT(p.col, 3);
    p = SH(3, 4, 0, 2, 0, 2, 1, 1); /* later line: only the line moves */
    CHECK_INT(p.line, 4); CHECK_INT(p.col, 4);
    p = SH(1, 0, 0, 3, 1, 0, 0, 3); /* join: start of joined line */
    CHECK_INT(p.line, 0); CHECK_INT(p.col, 3);
    p = SH(1, 2, 0, 3, 2, 1, 0, 3); /* inside a deleted range */
    CHECK_INT(p.line, 0); CHECK_INT(p.col, 3);
    p = SH(2, 3, 0, 3, 2, 1, 0, 3); /* after it on its last line */
    CHECK_INT(p.line, 0); CHECK_INT(p.col, 5);
}

int main(void)
{
    RUN(cursor_past_end);
    RUN(cursor_shift_edits);
    RUN(cursor_clamp_down_at_end);
    RUN(cursor_clamp_up_at_top);
    RUN(cursor_right_stops_at_last_char);
    RUN(cursor_empty_line_col0);
    RUN(cursor_want_column_preserved);
    RUN(cursor_utf8_steps);
    RUN(cursor_crlf_ignored);
    RUN(cursor_set_end_of_unterminated_line);
    RUN(cursor_set_clamps_and_sets_want);
    RUN(cursor_diagonal_vertical_first);
    RUN(cursor_scroll_down);
    RUN(cursor_scroll_up);
    RUN(cursor_scroll_zero_height);
    return TEST_EXIT();
}
