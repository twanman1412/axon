#define _DEFAULT_SOURCE
#include "buffer.h"
#include "diag.h"
#include "test.h"
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static char dir[] = "/tmp/axon_buffer_XXXXXX";
static char path[256];

static void write_file(const char *name, const char *data, size_t len) {
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "wb");
    if (f) {
        fwrite(data, 1, len, f);
        fclose(f);
    }
}

static struct buffer *open_data(const char *data, size_t len) {
    write_file("f", data, len);
    return buffer_open(path);
}

#define LINE_IS(b, n, s)                                                       \
    do {                                                                       \
        struct axon_line l_ = buffer_vtable()->line((b), 1, (n));              \
        CHECK_MEM(l_.utf8, l_.len, s, strlen(s));                              \
    } while (0)
#define COUNT(b) buffer_vtable()->line_count((b), 1)

TEST(buffer_lines_split) {
    struct buffer *b = open_data("a\nbc\n", 5);
    CHECK_INT(COUNT(b), 2);
    LINE_IS(b, 0, "a");
    LINE_IS(b, 1, "bc");
    buffer_free(b);
}

TEST(buffer_no_trailing_newline) {
    struct buffer *b = open_data("a\nbc", 4);
    CHECK_INT(COUNT(b), 2);
    LINE_IS(b, 1, "bc");
    buffer_free(b);
}

TEST(buffer_empty_file) {
    struct buffer *b = open_data("", 0);
    CHECK_INT(COUNT(b), 1);
    CHECK_INT(buffer_vtable()->line(b, 1, 0).len, 0);
    buffer_free(b);
}

TEST(buffer_crlf_kept) {
    struct buffer *b = open_data("a\r\n", 3);
    CHECK_INT(COUNT(b), 1);
    LINE_IS(b, 0, "a\r");
    buffer_free(b);
}

TEST(buffer_long_line) {
    char *s = malloc(100001);
    memset(s, 'x', 100000);
    s[100000] = '\n';
    struct buffer *b = open_data(s, 100001);
    CHECK_INT(COUNT(b), 1);
    CHECK_INT(buffer_vtable()->line(b, 1, 0).len, 100000);
    buffer_free(b);
    free(s);
}

TEST(buffer_many_lines) {
    size_t n = 200000;
    char *s = malloc(n * 7 + 1), *p = s;
    for (size_t i = 0; i < n; i++)
        p += sprintf(p, "%06zu\n", i);
    write_file("many", s, (size_t)(p - s));
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    struct buffer *b = buffer_open(path);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    double ms = (double)(t1.tv_sec - t0.tv_sec) * 1e3 + (double)(t1.tv_nsec - t0.tv_nsec) / 1e6;
    CHECK_INT(COUNT(b), 200000);
    LINE_IS(b, 199999, "199999");
    CHECK(ms < 500.0);
    buffer_free(b);
    free(s);
}

TEST(buffer_missing_path) {
    diag_reset();
    snprintf(path, sizeof path, "%s/nope", dir);
    struct buffer *b = buffer_open(path);
    CHECK_INT(COUNT(b), 1);
    CHECK_INT(buffer_vtable()->line(b, 1, 0).len, 0);
    CHECK_STR(buffer_vtable()->path(b, 1), path);
    CHECK_INT(diag_count(), 0);
    buffer_free(b);
}

TEST(buffer_directory) {
    diag_reset();
    struct buffer *b = buffer_open(dir);
    CHECK_INT(COUNT(b), 1);
    CHECK_INT(buffer_vtable()->line(b, 1, 0).len, 0);
    CHECK_INT(diag_count(), 1);
    char want[300];
    snprintf(want, sizeof want, "cannot read %s: Is a directory", dir);
    if (diag_count() == 1)
        CHECK_STR(diag_get(0), want);
    buffer_free(b);
    diag_reset();
}

TEST(buffer_unnamed) {
    struct buffer *b = buffer_open(NULL);
    CHECK(buffer_vtable()->path(b, 1) == NULL);
    CHECK_INT(COUNT(b), 1);
    buffer_free(b);
}

TEST(buffer_out_of_range) {
    struct buffer *b = open_data("a\nbc\n", 5);
    struct axon_line l = buffer_vtable()->line(b, 1, 5);
    CHECK_INT(l.len, 0);
    CHECK_STR(l.utf8, "");
    l = buffer_vtable()->line(b, 2, 0);
    CHECK_INT(l.len, 0);
    CHECK_INT(buffer_vtable()->line_count(b, 2), 1);
    CHECK(buffer_vtable()->path(b, 2) == NULL);
    CHECK_INT(buffer_vtable()->current(b), 1);
    CHECK_INT(buffer_vtable()->size, sizeof(struct axon_buffer_v1));
    buffer_free(b);
}

/* ---- editing (1.1) ---- */

#define VT buffer_vtable()
#define P(l, c) ((axon_pos){(l), (c)})

static struct axon_buffer_change last_change;
static int changes;
static void record(const struct axon_buffer_change *c, void *ud) {
    (void)ud;
    last_change = *c;
    changes++;
}

static bool pos_eq(axon_pos a, axon_pos b) { return a.line == b.line && a.col == b.col; }

/* The whole file as saved. */
static size_t slurp(const char *p, char *out, size_t cap) {
    FILE *f = fopen(p, "rb");
    if (!f)
        return (size_t)-1;
    size_t n = fread(out, 1, cap, f);
    fclose(f);
    return n;
}

TEST(buffer_insert_in_line) {
    struct buffer *b = open_data("abc\ndef\n", 8);
    buffer_on_change(b, record, NULL);
    changes = 0;
    CHECK(!VT->modified(b, 1));
    CHECK_INT(VT->replace(b, 1, P(0, 1), P(0, 1), "XY", 2), AXON_OK);
    LINE_IS(b, 0, "aXYbc");
    LINE_IS(b, 1, "def");
    CHECK_INT(COUNT(b), 2);
    CHECK(VT->modified(b, 1));
    CHECK_INT(changes, 1);
    CHECK(pos_eq(last_change.from, P(0, 1)) && pos_eq(last_change.old_to, P(0, 1)) &&
          pos_eq(last_change.new_to, P(0, 3)));
    buffer_free(b);
}

TEST(buffer_insert_newlines) {
    struct buffer *b = open_data("abc\n", 4);
    buffer_on_change(b, record, NULL);
    CHECK_INT(VT->replace(b, 1, P(0, 1), P(0, 1), "1\n22\n3", 6), AXON_OK);
    CHECK_INT(COUNT(b), 3);
    LINE_IS(b, 0, "a1");
    LINE_IS(b, 1, "22");
    LINE_IS(b, 2, "3bc");
    CHECK(pos_eq(last_change.new_to, P(2, 1)));
    CHECK_INT(VT->replace(b, 1, P(2, 3), P(2, 3), "\n", 1), AXON_OK); /* at the very end */
    CHECK_INT(COUNT(b), 4);
    LINE_IS(b, 3, "");
    CHECK(pos_eq(last_change.new_to, P(3, 0)));
    buffer_free(b);
}

TEST(buffer_delete_across_lines) {
    struct buffer *b = open_data("abc\ndef\nghi\n", 12);
    buffer_on_change(b, record, NULL);
    CHECK_INT(VT->replace(b, 1, P(0, 2), P(2, 1), "", 0), AXON_OK);
    CHECK_INT(COUNT(b), 1);
    LINE_IS(b, 0, "abhi");
    CHECK(pos_eq(last_change.old_to, P(2, 1)) && pos_eq(last_change.new_to, P(0, 2)));
    /* join: delete the line break */
    struct buffer *c = open_data("ab\ncd", 5);
    CHECK_INT(VT->replace(c, 1, P(0, 2), P(1, 0), NULL, 0), AXON_OK);
    LINE_IS(c, 0, "abcd");
    CHECK_INT(COUNT(c), 1);
    buffer_free(c);
    buffer_free(b);
}

TEST(buffer_replace_rejects) {
    struct buffer *b = open_data("abc\nd\n", 6);
    buffer_on_change(b, record, NULL);
    changes = 0;
    CHECK_INT(VT->replace(b, 1, P(0, 4), P(0, 4), "x", 1), AXON_ERR); /* past line end */
    CHECK_INT(VT->replace(b, 1, P(2, 0), P(2, 0), "x", 1), AXON_ERR); /* no line 2 */
    CHECK_INT(VT->replace(b, 1, P(1, 0), P(0, 1), "", 0), AXON_ERR);  /* from > to */
    CHECK_INT(VT->replace(b, 1, P(0, 2), P(0, 1), "", 0), AXON_ERR);
    CHECK_INT(VT->replace(b, 2, P(0, 0), P(0, 0), "x", 1), AXON_ERR); /* unknown id */
    CHECK_INT(VT->replace(b, 1, P(0, 0), P(0, 0), NULL, 1), AXON_ERR);
    CHECK_INT(changes, 0);
    CHECK(!VT->modified(b, 1));
    LINE_IS(b, 0, "abc");
    buffer_free(b);
}

/* Text taken from the buffer itself may be passed back in. */
TEST(buffer_replace_aliasing) {
    struct buffer *b = open_data("hello\n", 6);
    struct axon_line l = VT->line(b, 1, 0);
    CHECK_INT(VT->replace(b, 1, P(0, 5), P(0, 5), l.utf8, l.len), AXON_OK);
    LINE_IS(b, 0, "hellohello");
    buffer_free(b);
}

TEST(buffer_save_round_trip) {
    char buf[64];
    struct buffer *b = open_data("a\r\nb\r\n", 6);
    CHECK_INT(VT->replace(b, 1, P(1, 0), P(1, 0), "x", 1), AXON_OK);
    CHECK_INT(VT->save(b, 1), AXON_OK);
    CHECK(!VT->modified(b, 1));
    size_t n = slurp(path, buf, sizeof buf);
    CHECK_MEM(buf, n, "a\r\nxb\r\n", 7);
    buffer_free(b);

    b = open_data("no newline", 10); /* kept without one */
    CHECK_INT(VT->replace(b, 1, P(0, 0), P(0, 0), "! ", 2), AXON_OK);
    CHECK_INT(VT->save(b, 1), AXON_OK);
    n = slurp(path, buf, sizeof buf);
    CHECK_MEM(buf, n, "! no newline", 12);
    buffer_free(b);

    b = open_data("", 0); /* an empty file gets one once it has text */
    CHECK_INT(VT->save(b, 1), AXON_OK);
    CHECK_INT(slurp(path, buf, sizeof buf), 0);
    CHECK_INT(VT->replace(b, 1, P(0, 0), P(0, 0), "hi", 2), AXON_OK);
    CHECK_INT(VT->save(b, 1), AXON_OK);
    n = slurp(path, buf, sizeof buf);
    CHECK_MEM(buf, n, "hi\n", 3);
    buffer_free(b);
}

TEST(buffer_save_new_file_and_mode) {
    char buf[64], p2[300];
    snprintf(p2, sizeof p2, "%s/new.txt", dir);
    struct buffer *b = buffer_open(p2);
    CHECK_INT(VT->replace(b, 1, P(0, 0), P(0, 0), "x\ny", 3), AXON_OK);
    CHECK_INT(VT->save(b, 1), AXON_OK);
    size_t n = slurp(p2, buf, sizeof buf);
    CHECK_MEM(buf, n, "x\ny\n", 4);
    buffer_free(b);

    CHECK_INT(chmod(p2, 0640), 0);
    b = buffer_open(p2);
    CHECK_INT(VT->save(b, 1), AXON_OK);
    struct stat st;
    CHECK_INT(stat(p2, &st), 0);
    CHECK_INT(st.st_mode & 07777, 0640);
    buffer_free(b);
    unlink(p2);
}

TEST(buffer_save_through_symlink) {
    char buf[64], target[300], link[300];
    snprintf(target, sizeof target, "%s/target.txt", dir);
    snprintf(link, sizeof link, "%s/link.txt", dir);
    FILE *f = fopen(target, "w");
    fputs("old\n", f);
    fclose(f);
    CHECK_INT(symlink(target, link), 0);
    struct buffer *b = buffer_open(link);
    CHECK_INT(VT->replace(b, 1, P(0, 0), P(0, 3), "new", 3), AXON_OK);
    CHECK_INT(VT->save(b, 1), AXON_OK);
    struct stat st;
    CHECK_INT(lstat(link, &st), 0);
    CHECK(S_ISLNK(st.st_mode));
    size_t n = slurp(target, buf, sizeof buf);
    CHECK_MEM(buf, n, "new\n", 4);
    buffer_free(b);
    unlink(link);
    unlink(target);
}

TEST(buffer_save_fails) {
    struct buffer *b = buffer_open(NULL);
    CHECK_INT(VT->save(b, 1), AXON_ERR);
    buffer_free(b);
    char p2[300];
    snprintf(p2, sizeof p2, "%s/no/such/dir.txt", dir);
    b = buffer_open(p2);
    CHECK_INT(VT->replace(b, 1, P(0, 0), P(0, 0), "x", 1), AXON_OK);
    CHECK_INT(VT->save(b, 1), AXON_ERR);
    CHECK(VT->modified(b, 1));
    buffer_free(b);
}

int main(void) {
    if (!mkdtemp(dir)) {
        perror("mkdtemp");
        return 1;
    }
    RUN(buffer_lines_split);
    RUN(buffer_no_trailing_newline);
    RUN(buffer_empty_file);
    RUN(buffer_crlf_kept);
    RUN(buffer_long_line);
    RUN(buffer_many_lines);
    RUN(buffer_missing_path);
    RUN(buffer_directory);
    RUN(buffer_unnamed);
    RUN(buffer_out_of_range);
    RUN(buffer_insert_in_line);
    RUN(buffer_insert_newlines);
    RUN(buffer_delete_across_lines);
    RUN(buffer_replace_rejects);
    RUN(buffer_replace_aliasing);
    RUN(buffer_save_round_trip);
    RUN(buffer_save_new_file_and_mode);
    RUN(buffer_save_through_symlink);
    RUN(buffer_save_fails);
    char cmd[300];
    snprintf(cmd, sizeof cmd, "%s/f", dir);
    unlink(cmd);
    snprintf(cmd, sizeof cmd, "%s/many", dir);
    unlink(cmd);
    rmdir(dir);
    return TEST_EXIT();
}
