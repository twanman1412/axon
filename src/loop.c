#define _GNU_SOURCE
#include "loop.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

struct watch {
    int fd;
    uint32_t events;
    void (*cb)(int, uint32_t, void *);
    void *ud;
    bool dead;
};

struct timer {
    int64_t id;
    int64_t due_ns;
    int64_t interval_ns;
    bool repeat;
    bool dead;
    void (*cb)(void *);
    void *ud;
};

struct post {
    void (*cb)(void *);
    void *ud;
};

struct loop {
    struct watch *w;
    size_t nw, cw;
    struct timer *t;
    size_t nt, ct;
    int64_t next_id;
    void (*idle)(void *);
    void *idle_ud;
    bool stop;

    pthread_mutex_t mu;
    struct post *q;
    size_t nq, cq;
    int wake[2];
};

static int64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
}

struct loop *loop_new(void) {
    struct loop *l = calloc(1, sizeof *l);
    if (!l) return NULL;
    l->next_id = 1;
    pthread_mutex_init(&l->mu, NULL);
    if (pipe2(l->wake, O_NONBLOCK | O_CLOEXEC) != 0) {
        pthread_mutex_destroy(&l->mu);
        free(l);
        return NULL;
    }
    return l;
}

void loop_free(struct loop *l) {
    if (!l) return;
    close(l->wake[0]);
    close(l->wake[1]);
    pthread_mutex_destroy(&l->mu);
    free(l->w);
    free(l->t);
    free(l->q);
    free(l);
}

int loop_watch(struct loop *l, int fd, uint32_t events,
               void (*cb)(int, uint32_t, void *), void *ud) {
    if (fd < 0 || !cb) return -1;
    for (size_t i = 0; i < l->nw; i++)
        if (!l->w[i].dead && l->w[i].fd == fd) {
            l->w[i] = (struct watch){fd, events, cb, ud, false};
            return 0;
        }
    if (l->nw == l->cw) {
        size_t nc = l->cw ? l->cw * 2 : 8;
        struct watch *p = realloc(l->w, nc * sizeof *p);
        if (!p) return -1;
        l->w = p;
        l->cw = nc;
    }
    l->w[l->nw++] = (struct watch){fd, events, cb, ud, false};
    return 0;
}

void loop_unwatch(struct loop *l, int fd) {
    for (size_t i = 0; i < l->nw; i++)
        if (!l->w[i].dead && l->w[i].fd == fd) l->w[i].dead = true;
}

int64_t loop_timer(struct loop *l, uint32_t ms, bool repeat,
                   void (*cb)(void *), void *ud) {
    if (!cb) return -1;
    if (l->nt == l->ct) {
        size_t nc = l->ct ? l->ct * 2 : 8;
        struct timer *p = realloc(l->t, nc * sizeof *p);
        if (!p) return -1;
        l->t = p;
        l->ct = nc;
    }
    int64_t iv = (int64_t)ms * 1000000;
    int64_t id = l->next_id++;
    l->t[l->nt++] = (struct timer){id, now_ns() + iv, iv, repeat, false, cb, ud};
    return id;
}

void loop_cancel(struct loop *l, int64_t id) {
    for (size_t i = 0; i < l->nt; i++)
        if (l->t[i].id == id) l->t[i].dead = true;
}

int loop_post(struct loop *l, void (*cb)(void *), void *ud) {
    if (!cb) return -1;
    pthread_mutex_lock(&l->mu);
    if (l->nq == l->cq) {
        size_t nc = l->cq ? l->cq * 2 : 16;
        struct post *p = realloc(l->q, nc * sizeof *p);
        if (!p) {
            pthread_mutex_unlock(&l->mu);
            return -1;
        }
        l->q = p;
        l->cq = nc;
    }
    l->q[l->nq++] = (struct post){cb, ud};
    pthread_mutex_unlock(&l->mu);
    char c = 'p';
    ssize_t r = write(l->wake[1], &c, 1); /* full pipe: wake already pending */
    (void)r;
    return 0;
}

void loop_set_idle(struct loop *l, void (*cb)(void *), void *ud) {
    l->idle = cb;
    l->idle_ud = ud;
}

void loop_stop(struct loop *l) { l->stop = true; }

static void compact(struct loop *l) {
    size_t j = 0;
    for (size_t i = 0; i < l->nw; i++)
        if (!l->w[i].dead) l->w[j++] = l->w[i];
    l->nw = j;
    j = 0;
    for (size_t i = 0; i < l->nt; i++)
        if (!l->t[i].dead) l->t[j++] = l->t[i];
    l->nt = j;
}

void loop_run_once(struct loop *l, int max_wait_ms) {
    compact(l);

    int64_t now = now_ns();
    int64_t wait_ms = max_wait_ms;
    for (size_t i = 0; i < l->nt; i++) {
        int64_t d = l->t[i].due_ns - now;
        int64_t ms = d <= 0 ? 0 : (d + 999999) / 1000000;
        if (wait_ms < 0 || ms < wait_ms) wait_ms = ms;
    }
    if (wait_ms > 1000000000) wait_ms = 1000000000;

    size_t nw = l->nw;
    struct pollfd *pf = malloc((nw + 1) * sizeof *pf);
    if (!pf) return;
    pf[0] = (struct pollfd){l->wake[0], POLLIN, 0};
    for (size_t i = 0; i < nw; i++)
        pf[i + 1] = (struct pollfd){l->w[i].fd, (short)l->w[i].events, 0};

    int n = poll(pf, (nfds_t)(nw + 1), (int)wait_ms);
    if (n < 0) {
        for (size_t i = 0; i <= nw; i++) pf[i].revents = 0;
    }

    if (pf[0].revents) {
        char buf[64];
        while (read(l->wake[0], buf, sizeof buf) > 0) {}
    }

    /* fds (indices are stable: removal only marks dead) */
    for (size_t i = 0; i < nw; i++) {
        if (!pf[i + 1].revents) continue;
        struct watch *w = &l->w[i];
        if (w->dead || w->fd != pf[i + 1].fd) continue;
        w->cb(w->fd, (uint32_t)(unsigned short)pf[i + 1].revents, w->ud);
    }
    free(pf);

    /* timers due now; timers added by callbacks wait for the next iteration */
    now = now_ns();
    size_t nt = l->nt;
    for (size_t i = 0; i < nt; i++) {
        if (l->t[i].dead || l->t[i].due_ns > now) continue;
        void (*cb)(void *) = l->t[i].cb;
        void *ud = l->t[i].ud;
        if (l->t[i].repeat) {
            l->t[i].due_ns += l->t[i].interval_ns;
            if (l->t[i].due_ns <= now) l->t[i].due_ns = now + l->t[i].interval_ns;
        } else {
            l->t[i].dead = true;
        }
        cb(ud);
    }

    /* posted callbacks, FIFO */
    pthread_mutex_lock(&l->mu);
    struct post *q = l->q;
    size_t nq = l->nq;
    l->q = NULL;
    l->nq = l->cq = 0;
    pthread_mutex_unlock(&l->mu);
    for (size_t i = 0; i < nq; i++) q[i].cb(q[i].ud);
    free(q);

    if (l->idle) l->idle(l->idle_ud);
}

void loop_run(struct loop *l) {
    l->stop = false;
    while (!l->stop) loop_run_once(l, -1);
}
