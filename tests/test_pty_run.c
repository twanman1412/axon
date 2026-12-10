#define _GNU_SOURCE
#include "pty_run.h"
#include "test.h"

#include <sys/wait.h>

static const char *find(const struct pty_result *r, const char *s) {
    return r->out ? memmem(r->out, r->len, s, strlen(s)) : NULL;
}

/* The child prints READY only after a pause. The pty echoes input as soon as it
 * is written, so the echo lands after READY only if the step waited for it. */
TEST(wait_for_holds_input_until_output_seen) {
    const char *argv[] = {"/bin/sh", "-c", "sleep 0.3; printf READY; read l; printf 'got:%s;' \"$l\"",
                          NULL};
    struct pty_step steps[] = {{.wait_for = "READY", .input = "zz\n", .len = 3}};
    struct pty_result r = pty_run(argv, 24, 80, steps, 1, 5000);
    CHECK(!r.timed_out);
    const char *ready = find(&r, "READY"), *echo = find(&r, "zz");
    CHECK(ready && echo && ready < echo);
    CHECK(find(&r, "got:zz;") != NULL);
    pty_result_free(&r);
}

/* Without wait_for, the step only sleeps delay_ms, as before. */
TEST(no_wait_for_sends_after_delay) {
    const char *argv[] = {"/bin/sh", "-c", "sleep 0.3; printf READY; read l; printf 'got:%s;' \"$l\"",
                          NULL};
    struct pty_step steps[] = {{.delay_ms = 0, .input = "zz\n", .len = 3}};
    struct pty_result r = pty_run(argv, 24, 80, steps, 1, 5000);
    CHECK(!r.timed_out);
    const char *ready = find(&r, "READY"), *echo = find(&r, "zz");
    CHECK(ready && echo && echo < ready);
    pty_result_free(&r);
}

/* A wait that never matches gives up at the run's timeout. */
TEST(wait_for_times_out) {
    const char *argv[] = {"/bin/sh", "-c", "sleep 5", NULL};
    struct pty_step steps[] = {{.wait_for = "NEVER", .input = "x", .len = 1}};
    struct pty_result r = pty_run(argv, 24, 80, steps, 1, 300);
    CHECK(r.timed_out);
    CHECK(find(&r, "x") == NULL);
    pty_result_free(&r);
}

int main(void) {
    RUN(wait_for_holds_input_until_output_seen);
    RUN(no_wait_for_sends_after_delay);
    RUN(wait_for_times_out);
    return TEST_EXIT();
}
