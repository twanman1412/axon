#define _GNU_SOURCE
#include "pty_run.h"
#include "test.h"
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

#define TIMEOUT_MS 5000
#define ESC_GAP 100 /* past the decoder's Esc timeout, so Esc is not Alt-<key> */

static char file_dir[] = "/tmp/axon_e2e_edit_XXXXXX";
static char path[256];
static char *plugins;

static bool exited_ok(const struct pty_result *r) {
    return !r->timed_out && WIFEXITED(r->status) && WEXITSTATUS(r->status) == 0;
}

static void put(const char *data) {
    FILE *f = fopen(path, "wb");
    fputs(data, f);
    fclose(f);
}

/* The file's bytes equal want. */
static bool file_is(const char *want) {
    char buf[256];
    FILE *f = fopen(path, "rb");
    if (!f)
        return false;
    size_t n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    if (n != strlen(want) || memcmp(buf, want, n) != 0) {
        fprintf(stderr, "file is \"%.*s\", want \"%s\"\n", (int)n, buf, want);
        return false;
    }
    return true;
}

#define STEP(s) {.delay_ms = ESC_GAP, .input = (s), .len = sizeof(s) - 1}

/* Types `keys` in insert mode from the start of the file, then Esc, Ctrl-S, q.
 * Returns the last cursor position ("row;col") or NULL. */
static const char *edit(const char *keys, size_t len) {
    static char cursor[32];
    const char *argv[] = {AXON_BIN, "--plugin-dir", plugins, path, NULL};
    struct pty_step steps[] = {{.wait_for = PTY_READY, .input = "i", .len = 1},
                               {.delay_ms = ESC_GAP, .input = keys, .len = len},
                               STEP("\x1b"), STEP("\x13"), STEP("q")};
    struct pty_result r = pty_run(argv, 24, 80, steps, 5, TIMEOUT_MS);
    CHECK(exited_ok(&r));
    const char *c = pty_last_cursor(&r);
    snprintf(cursor, sizeof cursor, "%s", c ? c : "");
    pty_result_free(&r);
    return cursor;
}

TEST(e2e_edit_type_and_save) {
    put("abc\ndef\n");
    const char *c = edit("X\xc3\xa9", 3);
    CHECK(file_is("X\xc3\xa9" "abc\ndef\n"));
    CHECK_STR(c, "1;2"); /* Esc steps back onto the last typed character */
}

TEST(e2e_edit_enter_and_backspace) {
    put("abc\ndef\n");
    /* "12" Enter "3" BS BS: the second backspace joins the lines again */
    edit("12\r3\x7f\x7f", 6);
    CHECK(file_is("12abc\ndef\n"));
    put("abc\ndef\n");
    edit("1\r2\r", 4);
    CHECK(file_is("1\n2\nabc\ndef\n"));
}

TEST(e2e_edit_delete_forward) {
    put("abc\n\ndef\n");
    edit("\x1b[3~\x1b[3~\x1b[3~\x1b[3~\x1b[3~", 20); /* abc, the line break, the empty line */
    CHECK(file_is("def\n"));
}

TEST(e2e_edit_crlf_enter) {
    put("ab\r\n");
    edit("x\r", 2);
    CHECK(file_is("x\r\nab\r\n"));
}

/* In insert the cursor may sit at a line end; typing into an empty file puts
 * it after the text, and Esc steps back onto the last character. */
TEST(e2e_edit_append_past_end) {
    put("");
    const char *c = edit("hello", 5);
    CHECK(file_is("hello\n"));
    CHECK_STR(c, "1;5");
}

/* Ctrl-S with no file name logs an error and keeps running. */
TEST(e2e_edit_save_unnamed) {
    const char *argv[] = {AXON_BIN, "--plugin-dir", plugins, NULL};
    struct pty_step steps[] = {{.wait_for = PTY_READY, .input = "ix", .len = 2},
                               STEP("\x1b"), STEP("\x13"), STEP("q")};
    struct pty_result r = pty_run(argv, 24, 80, steps, 4, TIMEOUT_MS);
    CHECK(exited_ok(&r));
    pty_result_free(&r);
}

int main(void) {
    if (!mkdtemp(file_dir))
        return 1;
    snprintf(path, sizeof path, "%s/f.txt", file_dir);
    plugins = pty_plugin_dir((const char *[]){"cursor", "mode", "motions", "insert", NULL});
    RUN(e2e_edit_type_and_save);
    RUN(e2e_edit_enter_and_backspace);
    RUN(e2e_edit_delete_forward);
    RUN(e2e_edit_crlf_enter);
    RUN(e2e_edit_append_past_end);
    RUN(e2e_edit_save_unnamed);
    pty_plugin_dir_free(plugins);
    unlink(path);
    rmdir(file_dir);
    return TEST_EXIT();
}
