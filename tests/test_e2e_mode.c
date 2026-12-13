#define _GNU_SOURCE
#include "pty_run.h"
#include "test.h"
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

#define TIMEOUT_MS 5000

static char file_dir[] = "/tmp/axon_e2e_mode_XXXXXX";
static char file_path[256];

static bool contains(const struct pty_result *r, const char *s) {
    return r->out && memmem(r->out, r->len, s, strlen(s)) != NULL;
}
static bool exited_ok(const struct pty_result *r) {
    return !r->timed_out && WIFEXITED(r->status) && WEXITSTATUS(r->status) == 0;
}

/* mode.so plus the fx_mode handler fixture */
static char *mode_dir(void) {
    char *dir = pty_plugin_dir((const char *[]){"mode", NULL});
    char dst[4096];
    snprintf(dst, sizeof dst, "%s/fx_mode.so", dir);
    if (symlink(AXON_FX_MODE, dst) != 0)
        perror("symlink fx_mode");
    return dir;
}

/* The renderer redraws only changed cells, so after the first frame a switch
 * shows up as just the new name at column 6 of the bottom row. */
#define SHOWN(name) "\x1b[24;6H\x1b[0m" name

/* `q` does nothing in normal; `i` enters insert, Esc returns, and an unconsumed
 * Ctrl-C still reaches the kernel's quit fallback. */
TEST(e2e_mode_switch_and_fallthrough) {
    char *dir = mode_dir();
    const char *argv[] = {AXON_BIN, "--plugin-dir", dir, file_path, NULL};
    struct pty_step steps[] = {
        {.wait_for = "MODE=normal", .input = "q", .len = 1},
        {.delay_ms = 100, .input = "i", .len = 1},
        {.wait_for = SHOWN("insert"), .input = "\x1b", .len = 1},
        {.wait_for = SHOWN("normal"), .input = "\x03", .len = 1},
    };
    struct pty_result r = pty_run(argv, 24, 80, steps, 4, TIMEOUT_MS);
    CHECK(exited_ok(&r));
    CHECK(contains(&r, SHOWN("insert")));
    CHECK(contains(&r, SHOWN("normal")));
    CHECK(!contains(&r, "MISMATCH"));
    CHECK(!contains(&r, "plugin problem"));
    pty_result_free(&r);
    pty_plugin_dir_free(dir);
}

TEST(e2e_mode_insert_quits) {
    char *dir = mode_dir();
    const char *argv[] = {AXON_BIN, "--plugin-dir", dir, file_path, NULL};
    struct pty_step steps[] = {
        {.wait_for = PTY_READY, .input = "i", .len = 1},
        {.wait_for = SHOWN("insert"), .input = "q", .len = 1},
    };
    struct pty_result r = pty_run(argv, 24, 80, steps, 2, TIMEOUT_MS);
    CHECK(exited_ok(&r));
    pty_result_free(&r);
    pty_plugin_dir_free(dir);
}

TEST(e2e_mode_initial_from_config) {
    char *dir = mode_dir();
    const char *argv[] = {AXON_BIN, "--plugin-dir", dir, file_path, NULL};
    struct pty_step steps[] = {{.wait_for = "MODE=insert", .input = "q", .len = 1}};
    struct pty_result r = pty_run_config("[plugin.mode]\ninitial = insert\n", argv, 24, 80, steps,
                                         1, TIMEOUT_MS);
    CHECK(exited_ok(&r));
    pty_result_free(&r);
    pty_plugin_dir_free(dir);
}

TEST(e2e_mode_bad_initial_falls_back) {
    char *dir = mode_dir();
    const char *argv[] = {AXON_BIN, "--plugin-dir", dir, file_path, NULL};
    struct pty_step steps[] = {{.wait_for = "MODE=normal", .input = "\x03", .len = 1}};
    struct pty_result r = pty_run_config("[plugin.mode]\ninitial = Bad.Mode\n", argv, 24, 80,
                                         steps, 1, TIMEOUT_MS);
    CHECK(exited_ok(&r));
    CHECK(contains(&r, "MODE=normal"));
    pty_result_free(&r);
    pty_plugin_dir_free(dir);
}

int main(void) {
    if (!mkdtemp(file_dir))
        return 1;
    snprintf(file_path, sizeof file_path, "%s/f.txt", file_dir);
    FILE *f = fopen(file_path, "w");
    if (!f)
        return 1;
    fputs("abc\n", f);
    fclose(f);
    RUN(e2e_mode_switch_and_fallthrough);
    RUN(e2e_mode_insert_quits);
    RUN(e2e_mode_initial_from_config);
    RUN(e2e_mode_bad_initial_falls_back);
    unlink(file_path);
    rmdir(file_dir);
    return TEST_EXIT();
}
