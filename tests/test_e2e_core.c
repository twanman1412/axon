#define _GNU_SOURCE
#include "pty_run.h"
#include "test.h"
#include <signal.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

#define TIMEOUT_MS 5000

static char *empty_dir;
static char file_dir[] = "/tmp/axon_e2e_XXXXXX";
static char file_path[256];

static bool contains(const struct pty_result *r, const char *s) {
    return r->out && memmem(r->out, r->len, s, strlen(s)) != NULL;
}

static bool exited_ok(const struct pty_result *r) {
    return !r->timed_out && WIFEXITED(r->status) && WEXITSTATUS(r->status) == 0;
}

TEST(e2e_zero_plugins_shows_file) {
    const char *argv[] = {AXON_BIN, "--plugin-dir", empty_dir, file_path, NULL};
    struct pty_step steps[] = {{.wait_for = PTY_READY, .input = "\x03", .len = 1}};
    struct pty_result r = pty_run(argv, 24, 80, steps, 1, TIMEOUT_MS);
    CHECK(contains(&r, "hello world"));
    CHECK(contains(&r, "second"));
    CHECK(exited_ok(&r));
    CHECK(contains(&r, "\x1b[?1049l"));
    CHECK(contains(&r, "\x1b[?25h"));
    pty_result_free(&r);
}

TEST(e2e_no_file) {
    const char *argv[] = {AXON_BIN, "--plugin-dir", empty_dir, NULL};
    struct pty_step steps[] = {{.wait_for = PTY_READY, .input = "\x03", .len = 1}};
    struct pty_result r = pty_run(argv, 24, 80, steps, 1, TIMEOUT_MS);
    CHECK(exited_ok(&r));
    CHECK(contains(&r, "\x1b[?1049h"));
    CHECK(contains(&r, "\x1b[?1049l"));
    pty_result_free(&r);
}

TEST(e2e_bad_option) {
    const char *argv[] = {AXON_BIN, "--bogus", NULL};
    struct pty_result r = pty_run(argv, 24, 80, NULL, 0, TIMEOUT_MS);
    CHECK(!r.timed_out);
    CHECK(WIFEXITED(r.status) && WEXITSTATUS(r.status) == 2);
    CHECK(contains(&r, "usage: axon [--plugin-dir DIR] [--version] [FILE]"));
    pty_result_free(&r);
}

TEST(e2e_version) {
    const char *argv[] = {AXON_BIN, "--version", NULL};
    struct pty_result r = pty_run(argv, 24, 80, NULL, 0, TIMEOUT_MS);
    CHECK(exited_ok(&r));
    CHECK(contains(&r, "axon 0.1.0"));
    pty_result_free(&r);
}

TEST(e2e_crash_restores_terminal) {
    const char *argv[] = {AXON_BIN, "--plugin-dir", AXON_CRASH_DIR, file_path, NULL};
    struct pty_step steps[] = {{.wait_for = PTY_READY, .input = "x", .len = 1}};
    struct pty_result r = pty_run(argv, 24, 80, steps, 1, TIMEOUT_MS);
    CHECK(!r.timed_out);
    CHECK(WIFSIGNALED(r.status) && WTERMSIG(r.status) == SIGSEGV);
    CHECK(contains(&r, "hello world"));
    CHECK(contains(&r, "\x1b[?1049l"));
    pty_result_free(&r);
}

TEST(e2e_stack_overflow_restores_terminal) {
    const char *argv[] = {AXON_BIN, "--plugin-dir", AXON_STACK_OVERFLOW_DIR, file_path, NULL};
    struct pty_step steps[] = {{.wait_for = PTY_READY, .input = "x", .len = 1}};
    struct pty_result r = pty_run(argv, 24, 80, steps, 1, TIMEOUT_MS);
    CHECK(!r.timed_out);
    CHECK(WIFSIGNALED(r.status) && WTERMSIG(r.status) == SIGSEGV);
    CHECK(contains(&r, "hello world"));
    CHECK(contains(&r, "\x1b[?1049l"));
    pty_result_free(&r);
}

TEST(e2e_div_by_zero_restores_terminal) {
    const char *argv[] = {AXON_BIN, "--plugin-dir", AXON_FPE_DIR, file_path, NULL};
    struct pty_step steps[] = {{.wait_for = PTY_READY, .input = "x", .len = 1}};
    struct pty_result r = pty_run(argv, 24, 80, steps, 1, TIMEOUT_MS);
    CHECK(!r.timed_out);
    CHECK(WIFSIGNALED(r.status) && WTERMSIG(r.status) == SIGFPE);
    CHECK(contains(&r, "hello world"));
    CHECK(contains(&r, "\x1b[?1049l"));
    pty_result_free(&r);
}

TEST(e2e_resize_no_crash) {
    const char *argv[] = {AXON_BIN, "--plugin-dir", empty_dir, file_path, NULL};
    struct pty_step steps[] = {
        {.wait_for = PTY_READY, .input = NULL, .resize_rows = 1, .resize_cols = 10},
        {.delay_ms = 200, .input = NULL, .resize_rows = 0, .resize_cols = 0},
        {.delay_ms = 200, .input = "\x03", .len = 1},
    };
    struct pty_result r = pty_run(argv, 24, 80, steps, 3, TIMEOUT_MS);
    CHECK(exited_ok(&r));
    CHECK(contains(&r, "\x1b[?1049l"));
    pty_result_free(&r);
}

TEST(e2e_view_wrapper_gets_own_host) {
    const char *argv[] = {AXON_BIN, "--plugin-dir", AXON_VIEW_WRAP_DIR, file_path, NULL};
    struct pty_step steps[] = {{.wait_for = PTY_READY, .input = "\x03", .len = 1}};
    struct pty_result r = pty_run_config("[plugin.fx_view_wrap]\nmarker = WRAPPED-OK\n", argv, 24,
                                         80, steps, 1, TIMEOUT_MS);
    CHECK(exited_ok(&r));
    CHECK(contains(&r, "WRAPPED-OK"));
    CHECK(contains(&r, "second")); /* the inner view still draws */
    pty_result_free(&r);
}

TEST(e2e_layout_before_startup_and_diagnostics) {
    const char *argv[] = {AXON_BIN, "--plugin-dir", AXON_STARTUP_DIR, file_path, NULL};
    struct pty_step steps[] = {{.wait_for = PTY_READY, .input = "\x03", .len = 1}};
    struct pty_result r = pty_run(argv, 24, 80, steps, 1, TIMEOUT_MS);
    CHECK(exited_ok(&r));
    /* 24 rows minus the fixture's absolute row 0 and its 1-row bottom edge */
    CHECK(contains(&r, "STARTUP-H=22 DIAG-ROW=1"));
    pty_result_free(&r);
}

int main(void) {
    if (!mkdtemp(file_dir))
        return 1;
    snprintf(file_path, sizeof file_path, "%s/f.txt", file_dir);
    FILE *f = fopen(file_path, "w");
    if (!f)
        return 1;
    fputs("hello world\nsecond\n", f);
    fclose(f);
    empty_dir = pty_plugin_dir(NULL);
    if (!empty_dir)
        return 1;

    RUN(e2e_zero_plugins_shows_file);
    RUN(e2e_no_file);
    RUN(e2e_bad_option);
    RUN(e2e_version);
    RUN(e2e_crash_restores_terminal);
    RUN(e2e_stack_overflow_restores_terminal);
    RUN(e2e_div_by_zero_restores_terminal);
    RUN(e2e_resize_no_crash);
    RUN(e2e_view_wrapper_gets_own_host);
    RUN(e2e_layout_before_startup_and_diagnostics);

    pty_plugin_dir_free(empty_dir);
    unlink(file_path);
    rmdir(file_dir);
    return TEST_EXIT();
}
