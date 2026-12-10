#define _POSIX_C_SOURCE 200809L
#include "diag.h"
#include "test.h"
#include <axon/axon.h>
#include <stdlib.h>
#include <unistd.h>

static void read_file(const char *path, char *buf, size_t cap) {
    FILE *f = fopen(path, "r");
    size_t n = 0;
    if (f) {
        n = fread(buf, 1, cap - 1, f);
        fclose(f);
    }
    buf[n] = '\0';
}

TEST(diag_banner_singular) {
    diag_reset();
    diag_add("statusline skipped: %s v%d missing", "cursor", 1);
    char *b = diag_banner("/x/axon.log");
    CHECK_STR(b, "axon: 1 plugin problem (statusline skipped: cursor v1 missing), see /x/axon.log");
    free(b);
    diag_reset();
}

TEST(diag_banner_plural) {
    diag_reset();
    diag_add("first");
    diag_add("second");
    char *b = diag_banner("/x/axon.log");
    CHECK_STR(b, "axon: 2 plugin problems (first), see /x/axon.log");
    free(b);
    diag_reset();
}

TEST(diag_empty_is_null) {
    diag_reset();
    CHECK_INT(diag_count(), 0);
    CHECK(diag_banner("/x") == NULL);
    CHECK(diag_summary("/x") == NULL);
}

TEST(diag_summary_lists_all) {
    diag_reset();
    diag_add("m1");
    diag_add("m2");
    char *s = diag_summary("/x/axon.log");
    CHECK_STR(s, "axon: 2 plugin problems:\n  - m1\n  - m2\nsee /x/axon.log\n");
    free(s);
    CHECK_INT(diag_count(), 2);
    CHECK_STR(diag_get(1), "m2");
    CHECK_STR(diag_all()[0], "m1");
    diag_reset();
}

TEST(diag_log_writes_line) {
    char dir[] = "/tmp/axon_diag_XXXXXX";
    CHECK(mkdtemp(dir) != NULL);
    char path[256], buf[1024];
    snprintf(path, sizeof path, "%s/sub/dir/axon.log", dir);
    diag_reset();
    diag_init(path);
    axlog(AXON_LOG_INFO, "cursor", "hi");
    diag_add("boom %d", 7);
    diag_init(NULL); /* closes the file */
    read_file(path, buf, sizeof buf);
    size_t n = strlen(buf);
    const char *tail = " INFO [cursor] hi\n";
    CHECK(n > strlen(tail) && strstr(buf, tail) != NULL);
    CHECK(buf[4] == '-' && buf[10] == 'T' && buf[13] == ':');
    CHECK(strstr(buf, " WARN [diag] boom 7\n") != NULL);
    diag_reset();
}

static void check_path(const char *got, const char *want) { CHECK_STR(got, want); }

TEST(diag_default_paths_respect_xdg) {
    setenv("XDG_STATE_HOME", "/s", 1);
    setenv("XDG_CONFIG_HOME", "/c", 1);
    check_path(diag_default_log_path(), "/s/axon/axon.log");
    check_path(diag_default_config_path(), "/c/axon/config");
    check_path(diag_default_plugin_dir(), "/c/axon/plugins");
    unsetenv("XDG_STATE_HOME");
    unsetenv("XDG_CONFIG_HOME");
    setenv("HOME", "/h", 1);
    check_path(diag_default_log_path(), "/h/.local/state/axon/axon.log");
    check_path(diag_default_config_path(), "/h/.config/axon/config");
    check_path(diag_default_plugin_dir(), "/h/.config/axon/plugins");
}

int main(void) {
    RUN(diag_banner_singular);
    RUN(diag_banner_plural);
    RUN(diag_empty_is_null);
    RUN(diag_summary_lists_all);
    RUN(diag_log_writes_line);
    RUN(diag_default_paths_respect_xdg);
    return TEST_EXIT();
}
