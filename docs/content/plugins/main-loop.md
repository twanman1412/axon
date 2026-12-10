+++
title = "Main loop and threads"
description = "File descriptors, timers, and handing work back from your own threads."
weight = 60
+++

One thread runs all plugin code: `init` and `deinit`, command and event
handlers, draw functions, and the callbacks below. Nothing in a plugin runs
concurrently with anything else in axon unless the plugin starts a thread of
its own. A callback that blocks stalls the whole editor, so do slow work on a
thread and hand the result back with `post`.

## One iteration

The loop waits in `poll(2)` on standard input, the kernel's resize pipe, every
watched fd and the earliest timer. Then, in order:

1. callbacks of the fds that are ready,
2. timers that are due,
3. callbacks posted from other threads, first in first out,
4. a frame, if anything asked for a redraw.

```c
typedef void (*axon_fd_fn)(const struct axon_host *h, int fd, uint32_t revents, void *ud);
typedef void (*axon_cb_fn)(const struct axon_host *h, void *ud);
```

## File descriptors

```c
/* events: POLLIN/POLLOUT bits. Re-watching an fd you watch updates it; an fd
 * another plugin watches gives AXON_ERR_CONFLICT. */
int (*watch_fd)(const struct axon_host *, int fd, uint32_t events, axon_fd_fn fn, void *ud);
void (*unwatch_fd)(const struct axon_host *, int fd);
```

`events` and `revents` are `poll(2)` bits from `<poll.h>`; `revents` can also
carry `POLLHUP` and `POLLERR`. `watch_fd` returns `AXON_OK`,
`AXON_ERR_CONFLICT` when another plugin watches the fd, or `AXON_ERR` when the
fd is negative, `fn` is `NULL`, or the fd is standard input or the kernel's own
resize pipe.

`unwatch_fd` stops watching an fd the plugin watches and is safe to call from
the fd's own callback. Neither call opens or closes anything: the fd stays
yours.

```c
#include "axon/axon.h"

#include <poll.h>
#include <unistd.h>

static int fds[2];

static void readable(const struct axon_host *h, int fd, uint32_t revents, void *ud) {
    (void)ud;
    char buf[256];
    ssize_t n = read(fd, buf, sizeof buf);
    if (n > 0)
        h->log(h, AXON_LOG_INFO, "read %zd bytes", n);
    if (n == 0 || (revents & (POLLHUP | POLLERR)))
        h->unwatch_fd(h, fd); /* unwatching does not close the fd */
}

static int pipe_init(const struct axon_host *h, void **ctx) {
    *ctx = NULL;
    if (pipe(fds) != 0)
        return AXON_ERR;
    if (h->watch_fd(h, fds[0], POLLIN, readable, NULL) != AXON_OK) {
        close(fds[0]);
        close(fds[1]);
        return AXON_ERR;
    }
    return AXON_OK;
}

static void pipe_deinit(void *ctx) {
    (void)ctx;
    close(fds[0]);
    close(fds[1]);
}

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "pipe",
    .version = "0.1",
    .init = pipe_init,
    .deinit = pipe_deinit,
};
```

## Timers

```c
int64_t (*add_timer)(const struct axon_host *, uint32_t ms, bool repeat, axon_cb_fn fn, void *ud);
void (*cancel_timer)(const struct axon_host *, int64_t id);
```

`add_timer` calls `fn` after `ms` milliseconds, and with `repeat` every `ms`
milliseconds after that. It returns the timer's id, `1` or more, or `-1` when
`fn` is `NULL` or memory runs out. A one-shot timer is gone once it has
fired. `cancel_timer` cancels one of the plugin's own timers and may be called
from that timer's callback. A timer added inside a timer callback is checked
from the next iteration on.

The bar plugin from [regions and drawing](@/plugins/regions-and-drawing.md#style)
gets its count from a repeating timer. Add `tick` and start the timer at the
end of `bar_init`:

```c
static void tick(const struct axon_host *h, void *ud) {
    (void)ud;
    ticks++;
    h->request_redraw(h); /* draw() runs in this iteration's frame */
}

static int bar_init(const struct axon_host *h, void **ctx) {
    *ctx = NULL;
    struct axon_region_spec spec = {
        .size = sizeof(struct axon_region_spec),
        .kind = AXON_REGION_ROW,
        .row = -1, /* the last row */
    };
    if (h->claim_region(h, &spec, draw, NULL) < 0)
        return AXON_ERR;
    return h->add_timer(h, 1000, true, tick, NULL) < 0 ? AXON_ERR : AXON_OK;
}
```

Timers, fd watches and regions of a plugin that is skipped after `init` are
removed with it.

## Threads

```c
int (*post)(const struct axon_host *, axon_cb_fn fn, void *ud); /* the only thread-safe function */
```

`post` is the one host function a plugin may call from any thread. It queues
`fn(host, ud)` to run on the main thread in step 3 of an iteration and wakes
the loop. It returns `AXON_OK`, or `AXON_ERR` when `fn` is `NULL` or memory
runs out. Callbacks still queued when the loop stops never run.

Everything else, including `log` and `request_redraw`, is for the main
thread only: call it from the posted callback.

{% <callout kind="warning" title="Join your threads in deinit"> %}
After `deinit` returns, the kernel closes the plugin's shared object and its
code is unmapped. A thread still running then crashes axon. Every thread a
plugin starts must be stopped and joined in `deinit`.
{% </callout> %}

```c
#include "axon/axon.h"

#include <pthread.h>
#include <stdlib.h>

struct job {
    const struct axon_host *host;
    pthread_t thread;
    size_t result;
};

/* Runs on the main loop thread. */
static void done(const struct axon_host *h, void *ud) {
    struct job *j = ud;
    h->log(h, AXON_LOG_INFO, "worker finished: %zu", j->result);
}

/* Runs on the worker thread: only post() may touch the host here. */
static void *work(void *arg) {
    struct job *j = arg;
    j->result = 42; /* slow work goes here */
    j->host->post(j->host, done, j);
    return NULL;
}

static int worker_init(const struct axon_host *h, void **ctx) {
    struct job *j = calloc(1, sizeof *j);
    if (!j)
        return AXON_ERR;
    j->host = h;
    if (pthread_create(&j->thread, NULL, work, j) != 0) {
        free(j);
        return AXON_ERR;
    }
    *ctx = j;
    return AXON_OK;
}

static void worker_deinit(void *ctx) {
    struct job *j = ctx;
    pthread_join(j->thread, NULL); /* before the kernel unloads this code */
    free(j);
}

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "worker",
    .version = "0.1",
    .init = worker_init,
    .deinit = worker_deinit,
};
```

A long-running thread needs a way to be told to stop, such as a flag it
checks or a pipe it polls, which `deinit` uses before joining. Build with
`-pthread`.
