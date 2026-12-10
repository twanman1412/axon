#ifndef AXON_LOOP_H
#define AXON_LOOP_H

#include <stdbool.h>
#include <stdint.h>

struct loop;

struct loop *loop_new(void);
void loop_free(struct loop *l);

/* events/revents are poll(2) flags. Safe to call from callbacks. */
int loop_watch(struct loop *l, int fd, uint32_t events,
               void (*cb)(int fd, uint32_t revents, void *ud), void *ud);
void loop_unwatch(struct loop *l, int fd);

/* Returns a timer id (>= 1), or -1 on failure. */
int64_t loop_timer(struct loop *l, uint32_t ms, bool repeat,
                   void (*cb)(void *ud), void *ud);
void loop_cancel(struct loop *l, int64_t id);

/* The only thread-safe entry point. Never blocks indefinitely. */
int loop_post(struct loop *l, void (*cb)(void *ud), void *ud);

/* Runs once at the end of every iteration. */
void loop_set_idle(struct loop *l, void (*cb)(void *ud), void *ud);

void loop_run(struct loop *l);
void loop_stop(struct loop *l);
/* Blocks at most max_wait_ms (-1 = no limit; shorter if a timer is due). */
void loop_run_once(struct loop *l, int max_wait_ms);

#endif
