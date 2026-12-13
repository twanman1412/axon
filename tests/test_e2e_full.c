#define _GNU_SOURCE
#include "pty_run.h"
#include "test.h"
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

#define TIMEOUT_MS 5000

static char file_dir[] = "/tmp/axon_e2e_full_XXXXXX";
static char path[256];

static bool contains(const struct pty_result *r, const char *s) {
    return r->out && memmem(r->out, r->len, s, strlen(s)) != NULL;
}
static bool exited_ok(const struct pty_result *r) {
    return !r->timed_out && WIFEXITED(r->status) && WEXITSTATUS(r->status) == 0;
}

TEST(e2e_full_flow) {
    char *dir = pty_plugin_dir((const char *[]){"cursor", "mode", "motions", "statusline", NULL});
    const char *argv[] = {AXON_BIN, "--plugin-dir", dir, path, NULL};
    struct pty_step steps[] = {{.wait_for = PTY_READY, .input = "jjl", .len = 3},
                               {.delay_ms = 100, .input = "q", .len = 1}};
    struct pty_result r = pty_run(argv, 24, 80, steps, 2, TIMEOUT_MS);
    CHECK(exited_ok(&r));
    CHECK(contains(&r, "test.txt  1:1"));
    CHECK(contains(&r, "3:2"));
    const char *c = pty_last_cursor(&r);
    CHECK(c && strcmp(c, "3;2") == 0);
    pty_result_free(&r);
    pty_plugin_dir_free(dir);
}

TEST(e2e_full_statusline_bottom_row) {
    char *dir = pty_plugin_dir((const char *[]){"cursor", "mode", "motions", "statusline", NULL});
    const char *argv[] = {AXON_BIN, "--plugin-dir", dir, path, NULL};
    struct pty_step steps[] = {{.wait_for = PTY_READY, .input = "q", .len = 1}};
    struct pty_result r = pty_run(argv, 24, 80, steps, 1, TIMEOUT_MS);
    CHECK(exited_ok(&r));
    const char *p = r.out ? memmem(r.out, r.len, "\x1b[24;1H", 7) : NULL;
    CHECK(p != NULL);
    if (p) {
        p += 7;
        if (p[0] == '\x1b' && p[1] == '[') { /* skip one SGR */
            while (*p && *p != 'm') p++;
            if (*p) p++;
        }
        CHECK(strncmp(p, "test.txt", 8) == 0);
    }
    pty_result_free(&r);
    pty_plugin_dir_free(dir);
}

TEST(e2e_full_config_disable) {
    char *dir = pty_plugin_dir((const char *[]){"cursor", "mode", "motions", "statusline", NULL});
    const char *argv[] = {AXON_BIN, "--plugin-dir", dir, path, NULL};
    struct pty_step steps[] = {{.wait_for = PTY_READY, .input = "q", .len = 1}};
    struct pty_result r = pty_run_config("[plugin.statusline]\nenabled = false\n", argv, 24, 80,
                                         steps, 1, TIMEOUT_MS);
    CHECK(exited_ok(&r));
    CHECK(!contains(&r, "test.txt  1:1"));
    CHECK(!contains(&r, "plugin problem"));
    pty_result_free(&r);
    pty_plugin_dir_free(dir);
}

int main(void) {
    if (!mkdtemp(file_dir))
        return 1;
    snprintf(path, sizeof path, "%s/test.txt", file_dir);
    FILE *f = fopen(path, "w");
    if (!f)
        return 1;
    fputs("abc\ndef\nghi\njkl\n", f);
    fclose(f);
    RUN(e2e_full_flow);
    RUN(e2e_full_statusline_bottom_row);
    RUN(e2e_full_config_disable);
    unlink(path);
    rmdir(file_dir);
    return TEST_EXIT();
}
