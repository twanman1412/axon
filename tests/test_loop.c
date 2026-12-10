#include "loop.h"
#include "test.h"
#include <poll.h>
#include <pthread.h>
#include <unistd.h>

static int hits, revents_seen, fires;
static struct loop *g_loop;

static void on_fd(int fd, uint32_t revents, void *ud) {
    char c;
    (void)ud;
    if (read(fd, &c, 1) == 1) hits++;
    revents_seen = (int)revents;
}

TEST(loop_fd_ready) {
    int p[2];
    CHECK_INT(pipe(p), 0);
    struct loop *l = loop_new();
    hits = 0;
    revents_seen = 0;
    CHECK_INT(loop_watch(l, p[0], POLLIN, on_fd, NULL), 0);
    loop_run_once(l, 0);
    CHECK_INT(hits, 0);
    CHECK_INT(write(p[1], "x", 1), 1);
    loop_run_once(l, 100);
    CHECK_INT(hits, 1);
    CHECK(revents_seen & POLLIN);
    loop_free(l);
    close(p[0]);
    close(p[1]);
}

static void on_timer(void *ud) {
    (void)ud;
    fires++;
}

TEST(loop_timer_once) {
    struct loop *l = loop_new();
    fires = 0;
    int64_t id = loop_timer(l, 10, false, on_timer, NULL);
    CHECK(id >= 1);
    for (int i = 0; i < 3; i++) loop_run_once(l, 50);
    CHECK_INT(fires, 1);
    loop_free(l);
}

static int64_t rep_id;
static void on_repeat(void *ud) {
    (void)ud;
    if (++fires == 3) loop_cancel(g_loop, rep_id);
}

TEST(loop_timer_repeat_cancel) {
    struct loop *l = loop_new();
    g_loop = l;
    fires = 0;
    rep_id = loop_timer(l, 5, true, on_repeat, NULL);
    for (int i = 0; i < 12; i++) loop_run_once(l, 20);
    CHECK_INT(fires, 3);
    loop_free(l);
}

static int ran;
static pthread_t loop_thread;
static int wrong_thread;
static void on_post(void *ud) {
    (void)ud;
    if (!pthread_equal(pthread_self(), loop_thread)) wrong_thread++;
    ran++;
}
static void *poster(void *arg) {
    for (int i = 0; i < 100; i++) loop_post(arg, on_post, NULL);
    return NULL;
}

TEST(loop_post_from_thread) {
    struct loop *l = loop_new();
    loop_thread = pthread_self();
    ran = wrong_thread = 0;
    pthread_t t;
    CHECK_INT(pthread_create(&t, NULL, poster, l), 0);
    for (int i = 0; i < 1000 && ran < 100; i++) loop_run_once(l, 10);
    pthread_join(t, NULL);
    loop_run_once(l, 0);
    CHECK_INT(ran, 100);
    CHECK_INT(wrong_thread, 0);
    loop_free(l);
}

static int pfd[2];
static void on_fd_unwatch(int fd, uint32_t revents, void *ud) {
    (void)revents;
    (void)ud;
    hits++;
    loop_unwatch(g_loop, fd);
}

TEST(loop_unwatch_in_callback) {
    CHECK_INT(pipe(pfd), 0);
    struct loop *l = loop_new();
    g_loop = l;
    hits = 0;
    loop_watch(l, pfd[0], POLLIN, on_fd_unwatch, NULL);
    CHECK_INT(write(pfd[1], "x", 1), 1);
    loop_run_once(l, 100);
    loop_run_once(l, 0);
    loop_run_once(l, 0);
    CHECK_INT(hits, 1);
    loop_free(l);
    close(pfd[0]);
    close(pfd[1]);
}

static int idles;
static void on_idle(void *ud) {
    (void)ud;
    idles++;
}

TEST(loop_idle_runs) {
    struct loop *l = loop_new();
    idles = 0;
    loop_set_idle(l, on_idle, NULL);
    loop_run_once(l, 0);
    loop_run_once(l, 0);
    CHECK_INT(idles, 2);
    loop_free(l);
}

static void stopper(void *ud) {
    (void)ud;
    loop_stop(g_loop);
}

TEST(loop_stop_ends_run) {
    struct loop *l = loop_new();
    g_loop = l;
    loop_timer(l, 5, false, stopper, NULL);
    loop_run(l);
    CHECK(1);
    loop_free(l);
}

int main(void) {
    RUN(loop_fd_ready);
    RUN(loop_timer_once);
    RUN(loop_timer_repeat_cancel);
    RUN(loop_post_from_thread);
    RUN(loop_unwatch_in_callback);
    RUN(loop_idle_runs);
    RUN(loop_stop_ends_run);
    return TEST_EXIT();
}
