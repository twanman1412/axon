#define _GNU_SOURCE
#include "pty_run.h"
#include "test.h"
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

#define TIMEOUT_MS 5000

static char file_dir[] = "/tmp/axon_e2e_mot_XXXXXX";
static char small_path[256], big_path[256];

static bool contains(const struct pty_result *r, const char *s) {
    return r->out && memmem(r->out, r->len, s, strlen(s)) != NULL;
}
static bool exited_ok(const struct pty_result *r) {
    return !r->timed_out && WIFEXITED(r->status) && WEXITSTATUS(r->status) == 0;
}
static const char *after_alt_exit(const struct pty_result *r) {
    const char *p = r->out ? memmem(r->out, r->len, "\x1b[?1049l", 8) : NULL;
    return p ? p : "";
}

TEST(e2e_motions_jjl) {
    char *dir = pty_plugin_dir((const char *[]){"cursor", "mode", "motions", NULL});
    const char *argv[] = {AXON_BIN, "--plugin-dir", dir, small_path, NULL};
    struct pty_step steps[] = {{.wait_for = PTY_READY, .input = "jjl", .len = 3},
                               {.delay_ms = 100, .input = "q", .len = 1}};
    struct pty_result r = pty_run(argv, 24, 80, steps, 2, TIMEOUT_MS);
    CHECK(exited_ok(&r));
    const char *c = pty_last_cursor(&r);
    CHECK(c && strcmp(c, "3;2") == 0);
    pty_result_free(&r);
    pty_plugin_dir_free(dir);
}

TEST(e2e_motions_scroll) {
    char *dir = pty_plugin_dir((const char *[]){"cursor", "mode", "motions", NULL});
    const char *argv[] = {AXON_BIN, "--plugin-dir", dir, big_path, NULL};
    struct pty_step steps[] = {{.wait_for = PTY_READY, .input = "jjjjjjjjjjjjjjj", .len = 15},
                               {.delay_ms = 100, .input = "q", .len = 1}};
    struct pty_result r = pty_run(argv, 10, 80, steps, 2, TIMEOUT_MS);
    CHECK(exited_ok(&r));
    const char *c = pty_last_cursor(&r);
    CHECK(c && strncmp(c, "10;", 3) == 0);
    /* The renderer only redraws changed cells: "line15" -> "line16" on the last row is
     * emitted as a cursor move to column 6 plus "6", never as the contiguous text. */
    CHECK(contains(&r, "\x1b[10;6H6"));
    pty_result_free(&r);
    pty_plugin_dir_free(dir);
}

TEST(e2e_motions_missing_cursor) {
    char *dir = pty_plugin_dir((const char *[]){"mode", "motions", NULL});
    const char *argv[] = {AXON_BIN, "--plugin-dir", dir, small_path, NULL};
    struct pty_step steps[] = {{.wait_for = PTY_READY, .input = "\x03", .len = 1}};
    struct pty_result r = pty_run(argv, 24, 80, steps, 1, TIMEOUT_MS);
    CHECK(exited_ok(&r));
    CHECK(contains(&r, "axon: 1 plugin problem (motions skipped: cursor v1 missing)"));
    CHECK(strstr(after_alt_exit(&r), "  - motions skipped: cursor v1 missing") != NULL);
    pty_result_free(&r);
    pty_plugin_dir_free(dir);
}

/* In insert, `j` and `q` are swallowed; Esc returns to normal, where they work. */
TEST(e2e_motions_insert_round_trip) {
    char *dir = pty_plugin_dir((const char *[]){"cursor", "mode", "motions", "insert", NULL});
    const char *argv[] = {AXON_BIN, "--plugin-dir", dir, small_path, NULL};
    struct pty_step steps[] = {{.wait_for = PTY_READY, .input = "ijjq", .len = 4},
                               {.delay_ms = 100, .input = "\x1b", .len = 1},
                               {.delay_ms = 200, .input = "j", .len = 1},
                               {.delay_ms = 100, .input = "q", .len = 1}};
    struct pty_result r = pty_run(argv, 24, 80, steps, 4, TIMEOUT_MS);
    CHECK(exited_ok(&r));
    const char *c = pty_last_cursor(&r);
    CHECK(c && strcmp(c, "2;1") == 0);
    pty_result_free(&r);
    pty_plugin_dir_free(dir);
}

/* Without an insert plugin, `i` still switches mode and nothing handles insert
 * keys: they fall through, so only the kernel's Ctrl-C fallback acts. */
TEST(e2e_motions_insert_unhandled) {
    char *dir = pty_plugin_dir((const char *[]){"cursor", "mode", "motions", NULL});
    const char *argv[] = {AXON_BIN, "--plugin-dir", dir, small_path, NULL};
    struct pty_step steps[] = {{.wait_for = PTY_READY, .input = "ijq", .len = 3},
                               {.delay_ms = 100, .input = "\x03", .len = 1}};
    struct pty_result r = pty_run(argv, 24, 80, steps, 2, TIMEOUT_MS);
    CHECK(exited_ok(&r));
    const char *c = pty_last_cursor(&r);
    CHECK(c && strcmp(c, "1;1") == 0);
    pty_result_free(&r);
    pty_plugin_dir_free(dir);
}

TEST(e2e_motions_missing_mode) {
    char *dir = pty_plugin_dir((const char *[]){"cursor", "motions", NULL});
    const char *argv[] = {AXON_BIN, "--plugin-dir", dir, small_path, NULL};
    struct pty_step steps[] = {{.wait_for = PTY_READY, .input = "\x03", .len = 1}};
    struct pty_result r = pty_run(argv, 24, 80, steps, 1, TIMEOUT_MS);
    CHECK(exited_ok(&r));
    CHECK(contains(&r, "motions skipped: mode v1 missing"));
    pty_result_free(&r);
    pty_plugin_dir_free(dir);
}

int main(void) {
    if (!mkdtemp(file_dir))
        return 1;
    snprintf(small_path, sizeof small_path, "%s/s.txt", file_dir);
    snprintf(big_path, sizeof big_path, "%s/b.txt", file_dir);
    FILE *f = fopen(small_path, "w");
    if (!f)
        return 1;
    fputs("abc\ndef\nghi\njkl\n", f);
    fclose(f);
    f = fopen(big_path, "w");
    if (!f)
        return 1;
    for (int i = 1; i <= 30; i++)
        fprintf(f, "line%02d\n", i);
    fclose(f);

    RUN(e2e_motions_jjl);
    RUN(e2e_motions_scroll);
    RUN(e2e_motions_missing_cursor);
    RUN(e2e_motions_insert_round_trip);
    RUN(e2e_motions_insert_unhandled);
    RUN(e2e_motions_missing_mode);

    unlink(small_path);
    unlink(big_path);
    rmdir(file_dir);
    return TEST_EXIT();
}
