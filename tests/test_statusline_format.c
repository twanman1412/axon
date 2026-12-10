#include "statusline/format.h"
#include "test.h"

TEST(statusline_basename) {
    char buf[64];
    size_t n = statusline_format(buf, sizeof buf, "/tmp/x/test.txt", 2, 1);
    CHECK_STR(buf, "test.txt  3:2");
    CHECK_INT(n, strlen("test.txt  3:2"));
}

TEST(statusline_unnamed) {
    char buf[64];
    statusline_format(buf, sizeof buf, NULL, 0, 0);
    CHECK_STR(buf, "[No Name]  1:1");
}

TEST(statusline_truncates) {
    char buf[5];
    size_t n = statusline_format(buf, sizeof buf, "/tmp/x/test.txt", 2, 1);
    CHECK_INT(n, 4);
    CHECK_INT(strlen(buf), 4);
}

TEST(statusline_utf8_col) {
    const char *s = "\xc3\xa9 a"; /* "é a": bytes 2,1,1 */
    CHECK_INT(statusline_codepoint_col(s, strlen(s), 3), 2);
    CHECK_INT(statusline_codepoint_col(s, strlen(s), 0), 0);
    CHECK_INT(statusline_codepoint_col(s, strlen(s), 99), 3); /* bounded by length */
}

int main(void) {
    RUN(statusline_basename);
    RUN(statusline_unnamed);
    RUN(statusline_truncates);
    RUN(statusline_utf8_col);
    return TEST_EXIT();
}
