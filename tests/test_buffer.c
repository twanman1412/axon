#define _POSIX_C_SOURCE 200809L
#include "buffer.h"
#include "diag.h"
#include "test.h"
#include <stdlib.h>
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
    char cmd[300];
    snprintf(cmd, sizeof cmd, "%s/f", dir);
    unlink(cmd);
    snprintf(cmd, sizeof cmd, "%s/many", dir);
    unlink(cmd);
    rmdir(dir);
    return TEST_EXIT();
}
