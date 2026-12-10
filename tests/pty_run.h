#ifndef AXON_PTY_RUN_H
#define AXON_PTY_RUN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* One scripted action: if wait_for is non-NULL, read output until everything
 * read so far contains it (or the run's timeout_ms passes); then wait delay_ms
 * (reading output meanwhile); then send input. When resize_rows or resize_cols
 * is non-zero, or input is NULL, the step instead resizes the pty (TIOCSWINSZ)
 * to resize_rows x resize_cols and sends SIGWINCH. */
struct pty_step {
    uint32_t delay_ms;
    const char *input;
    size_t len;
    uint16_t resize_rows, resize_cols;
    const char *wait_for;
};

/* What axon writes once the terminal is in raw mode: wait for it before input. */
#define PTY_READY "\x1b[?1049h"

struct pty_result {
    int status;     /* waitpid status */
    bool timed_out; /* the child was killed after timeout_ms */
    char *out;      /* everything the child wrote (malloc'd, NUL-terminated) */
    size_t len;
};

/* Runs argv[0] (a path) in a fresh rows x cols pty with TERM=xterm-256color, a
 * temporary XDG_STATE_HOME / XDG_CONFIG_HOME and no core dumps. Plays the steps,
 * then reads until the child exits or timeout_ms (counted from the start) passes. */
struct pty_result pty_run(const char *const *argv, uint16_t rows, uint16_t cols,
                          const struct pty_step *steps, size_t n, int timeout_ms);
/* As pty_run, after writing config_text (if non-NULL) to $XDG_CONFIG_HOME/axon/config. */
struct pty_result pty_run_config(const char *config_text, const char *const *argv, uint16_t rows,
                                 uint16_t cols, const struct pty_step *steps, size_t n,
                                 int timeout_ms);
void pty_result_free(struct pty_result *r);

/* mkdtemp'd directory with symlinks to ${AXON_PLUGIN_BUILD_DIR}/<name>.so for each
 * name of the NULL-terminated list (NULL or empty = empty dir). Malloc'd path. */
char *pty_plugin_dir(const char *const *names);
/* Removes a directory made by pty_plugin_dir and frees the path. */
void pty_plugin_dir_free(char *dir);

/* The last "\x1b[<r>;<c>H" before the final "\x1b[?1049l", as "<r>;<c>" (static
 * storage), or NULL. */
const char *pty_last_cursor(const struct pty_result *r);

#endif
