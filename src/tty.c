#define _GNU_SOURCE
#include "tty.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

#define ENTER_SEQ "\x1b[?1049h\x1b[?25l"
#define LEAVE_SEQ "\x1b[0m\x1b[?25h\x1b[?1049l"

static struct termios saved;
static volatile sig_atomic_t entered;
static int winch_pipe[2] = {-1, -1};
static bool handlers_done;

static void write_all(const char *s, size_t n) {
    while (n > 0) {
        ssize_t w = write(STDOUT_FILENO, s, n);
        if (w < 0) {
            if (errno == EINTR) continue;
            return;
        }
        s += w;
        n -= (size_t)w;
    }
}

int tty_enter(void) {
    if (entered) return 0;
    if (!isatty(STDIN_FILENO)) return -1;
    if (tcgetattr(STDIN_FILENO, &saved) != 0) return -1;
    struct termios raw = saved;
    raw.c_lflag &= ~(tcflag_t)(ECHO | ICANON | ISIG | IEXTEN);
    raw.c_iflag &= ~(tcflag_t)(IXON | ICRNL);
    raw.c_oflag &= ~(tcflag_t)OPOST;
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) != 0) return -1;
    entered = 1;
    write_all(ENTER_SEQ, sizeof ENTER_SEQ - 1);
    return 0;
}

/* `entered` is cleared only after the restore, so a signal that interrupts a
 * restore in progress still restores (repeating it is harmless). */
static void restore(int when) {
    if (!entered) return;
    write_all(LEAVE_SEQ, sizeof LEAVE_SEQ - 1);
    tcsetattr(STDIN_FILENO, when, &saved);
    entered = 0;
}

void tty_leave(void) {
    restore(TCSAFLUSH);
}

/* Runs on the alternate signal stack (so a stack overflow can still restore)
 * with SA_RESETHAND, so the re-raise takes the default action. TCSANOW: never
 * wait on output draining from a dying process. */
static void fatal_handler(int sig) {
    restore(TCSANOW);
    signal(sig, SIG_DFL);
    raise(sig);
}

static void winch_handler(int sig) {
    (void)sig;
    int e = errno;
    if (winch_pipe[1] >= 0) {
        char c = 'w';
        ssize_t r = write(winch_pipe[1], &c, 1);
        (void)r; /* full pipe: a wake-up is already pending */
    }
    errno = e;
}

static void winch_init(void) {
    if (winch_pipe[0] >= 0) return;
    int p[2];
    if (pipe2(p, O_NONBLOCK | O_CLOEXEC) != 0) return;
    winch_pipe[0] = p[0];
    winch_pipe[1] = p[1];
}

int tty_winch_fd(void) {
    winch_init();
    return winch_pipe[0];
}

void tty_install_handlers(void) {
    if (handlers_done) return;
    handlers_done = true;
    winch_init();
    atexit(tty_leave);

    static char altstack[64 * 1024]; /* >= MINSIGSTKSZ on every Linux arch */
    stack_t ss = {.ss_sp = altstack, .ss_size = sizeof altstack, .ss_flags = 0};
    int onstack = sigaltstack(&ss, NULL) == 0 ? SA_ONSTACK : 0;

    struct sigaction sa = {0};
    sigemptyset(&sa.sa_mask);
    sa.sa_handler = fatal_handler;
    sa.sa_flags = onstack | SA_RESETHAND;
    const int fatal[] = {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL, SIGTRAP,
                         SIGSYS, SIGTERM, SIGHUP, SIGINT, SIGQUIT};
    for (size_t i = 0; i < sizeof fatal / sizeof fatal[0]; i++)
        sigaction(fatal[i], &sa, NULL);

    struct sigaction wa = {0};
    sigemptyset(&wa.sa_mask);
    wa.sa_handler = winch_handler;
    wa.sa_flags = SA_RESTART;
    sigaction(SIGWINCH, &wa, NULL);
}

void tty_size(uint32_t *rows, uint32_t *cols) {
    struct winsize ws;
    uint32_t r = 24, c = 80;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_row > 0 &&
        ws.ws_col > 0) {
        r = ws.ws_row;
        c = ws.ws_col;
    }
    if (rows) *rows = r;
    if (cols) *cols = c;
}
