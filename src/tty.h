#ifndef AXON_TTY_H
#define AXON_TTY_H

#include <stdint.h>

/* Raw mode + alternate screen. Returns 0, or -1 if stdin is not a tty. */
int tty_enter(void);
/* Idempotent and async-signal-safe; no-op unless tty_enter succeeded. */
void tty_leave(void);
/* Fatal-signal restore (on an alternate stack; SIGSEGV, SIGABRT, SIGBUS, SIGFPE,
 * SIGILL, SIGTRAP, SIGSYS, SIGTERM, SIGHUP, SIGINT, SIGQUIT, then re-raise),
 * atexit restore, SIGWINCH self-pipe. */
void tty_install_handlers(void);
/* Read end of the SIGWINCH self-pipe (non-blocking; the reader drains it). */
int tty_winch_fd(void);
void tty_size(uint32_t *rows, uint32_t *cols);

#endif
