#define _GNU_SOURCE
#include "pty_run.h"

#include <errno.h>
#include <ftw.h>
#include <poll.h>
#include <pty.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef AXON_PLUGIN_BUILD_DIR
#error "AXON_PLUGIN_BUILD_DIR must be defined"
#endif

static int64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void append(struct pty_result *r, size_t *cap, const char *s, size_t n) {
    if (r->len + n + 1 > *cap) {
        size_t nc = *cap ? *cap : 4096;
        while (nc < r->len + n + 1)
            nc *= 2;
        char *p = realloc(r->out, nc);
        if (!p)
            abort();
        r->out = p;
        *cap = nc;
    }
    memcpy(r->out + r->len, s, n);
    r->len += n;
    r->out[r->len] = 0;
}

/* Reads output until `until` (ms timestamp) or until the child hangs up.
 * Returns false once the master reports EOF/EIO. */
static bool pump(int fd, struct pty_result *r, size_t *cap, int64_t until) {
    for (;;) {
        int64_t left = until - now_ms();
        if (left < 0)
            left = 0;
        struct pollfd p = {fd, POLLIN, 0};
        int n = poll(&p, 1, (int)left);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return false;
        }
        if (n == 0)
            return true; /* deadline reached */
        char buf[4096];
        ssize_t got = read(fd, buf, sizeof buf);
        if (got > 0) {
            append(r, cap, buf, (size_t)got);
            continue;
        }
        if (got < 0 && errno == EINTR)
            continue;
        return false; /* EOF or EIO: the slave side is closed */
    }
}

/* As pump, but also stops (returning true) once the output contains needle. */
static bool pump_for(int fd, struct pty_result *r, size_t *cap, int64_t until, const char *needle) {
    size_t nlen = strlen(needle);
    for (;;) {
        if (r->len >= nlen && memmem(r->out, r->len, needle, nlen))
            return true;
        int64_t left = until - now_ms();
        if (left <= 0)
            return true; /* deadline reached */
        struct pollfd p = {fd, POLLIN, 0};
        int n = poll(&p, 1, (int)left);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return false;
        }
        if (n == 0)
            return true;
        char buf[4096];
        ssize_t got = read(fd, buf, sizeof buf);
        if (got > 0) {
            append(r, cap, buf, (size_t)got);
            continue;
        }
        if (got < 0 && errno == EINTR)
            continue;
        return false;
    }
}

static int rm_entry(const char *path, const struct stat *sb, int flag, struct FTW *ftw) {
    (void)sb;
    (void)flag;
    (void)ftw;
    remove(path);
    return 0;
}

static void rm_tree(const char *dir) {
    nftw(dir, rm_entry, 16, FTW_DEPTH | FTW_PHYS);
}

static void write_all(int fd, const char *s, size_t n) {
    while (n > 0) {
        ssize_t w = write(fd, s, n);
        if (w < 0) {
            if (errno == EINTR)
                continue;
            return;
        }
        s += w;
        n -= (size_t)w;
    }
}

struct pty_result pty_run(const char *const *argv, uint16_t rows, uint16_t cols,
                          const struct pty_step *steps, size_t n, int timeout_ms) {
    return pty_run_config(NULL, argv, rows, cols, steps, n, timeout_ms);
}

struct pty_result pty_run_config(const char *config_text, const char *const *argv, uint16_t rows,
                                 uint16_t cols, const struct pty_step *steps, size_t n,
                                 int timeout_ms) {
    struct pty_result r = {0};
    size_t cap = 0;
    append(&r, &cap, "", 0);

    char home[] = "/tmp/axon_pty_XXXXXX";
    if (!mkdtemp(home)) {
        r.status = -1;
        return r;
    }
    char state[sizeof home + 16], config[sizeof home + 16];
    snprintf(state, sizeof state, "%s/state", home);
    snprintf(config, sizeof config, "%s/config", home);
    if (config_text) {
        char path[sizeof home + 64];
        mkdir(config, 0700);
        snprintf(path, sizeof path, "%s/axon", config);
        mkdir(path, 0700);
        snprintf(path, sizeof path, "%s/axon/config", config);
        FILE *f = fopen(path, "w");
        if (f) {
            fputs(config_text, f);
            fclose(f);
        }
    }

    struct winsize ws = {.ws_row = rows, .ws_col = cols};
    int master;
    pid_t pid = forkpty(&master, NULL, NULL, &ws);
    if (pid < 0) {
        r.status = -1;
        rm_tree(home);
        return r;
    }
    if (pid == 0) {
        struct rlimit nocore = {0, 0};
        setrlimit(RLIMIT_CORE, &nocore);
        setenv("TERM", "xterm-256color", 1);
        setenv("XDG_STATE_HOME", state, 1);
        setenv("XDG_CONFIG_HOME", config, 1);
        execv(argv[0], (char *const *)argv);
        _exit(127);
    }

    int64_t deadline = now_ms() + timeout_ms;
    bool open = true;
    for (size_t i = 0; i < n && open; i++) {
        if (steps[i].wait_for) {
            open = pump_for(master, &r, &cap, deadline, steps[i].wait_for);
            if (!open || now_ms() >= deadline)
                break;
        }
        int64_t until = now_ms() + steps[i].delay_ms;
        if (until > deadline)
            until = deadline;
        open = pump(master, &r, &cap, until);
        if (!open || now_ms() >= deadline)
            break;
        const struct pty_step *s = &steps[i];
        if (s->resize_rows || s->resize_cols || !s->input) {
            struct winsize nws = {.ws_row = s->resize_rows, .ws_col = s->resize_cols};
            ioctl(master, TIOCSWINSZ, &nws);
            kill(pid, SIGWINCH);
        } else {
            write_all(master, s->input, s->len);
        }
    }
    if (open)
        pump(master, &r, &cap, deadline);

    int status = 0;
    pid_t w;
    while ((w = waitpid(pid, &status, WNOHANG)) == 0 && now_ms() < deadline) {
        struct timespec ts = {0, 5000000};
        nanosleep(&ts, NULL);
    }
    if (w == 0) {
        r.timed_out = true;
        kill(pid, SIGKILL);
        waitpid(pid, &status, 0);
    }
    /* collect anything written just before exit */
    pump(master, &r, &cap, now_ms());
    close(master);
    r.status = status;
    rm_tree(home);
    return r;
}

void pty_result_free(struct pty_result *r) {
    free(r->out);
    *r = (struct pty_result){0};
}

char *pty_plugin_dir(const char *const *names) {
    char tmpl[] = "/tmp/axon_plugins_XXXXXX";
    if (!mkdtemp(tmpl))
        return NULL;
    for (size_t i = 0; names && names[i]; i++) {
        char src[4096], dst[4096];
        snprintf(src, sizeof src, "%s/%s.so", AXON_PLUGIN_BUILD_DIR, names[i]);
        snprintf(dst, sizeof dst, "%s/%s.so", tmpl, names[i]);
        if (symlink(src, dst) != 0)
            perror("pty_plugin_dir: symlink");
    }
    return strdup(tmpl);
}

void pty_plugin_dir_free(char *dir) {
    if (!dir)
        return;
    rm_tree(dir);
    free(dir);
}

const char *pty_last_cursor(const struct pty_result *r) {
    static char buf[32];
    if (!r->out)
        return NULL;
    const char *end = r->out + r->len;
    for (const char *p = r->out; (p = memmem(p, (size_t)(r->out + r->len - p), "\x1b[?1049l", 8));
         p++)
        end = p;
    const char *best = NULL;
    size_t best_len = 0;
    for (const char *p = r->out; p < end; p++) {
        if (p[0] != '\x1b' || p + 1 >= end || p[1] != '[')
            continue;
        const char *q = p + 2, *digits = q;
        while (q < end && *q >= '0' && *q <= '9')
            q++;
        if (q == digits || q >= end || *q != ';')
            continue;
        const char *d2 = ++q;
        while (q < end && *q >= '0' && *q <= '9')
            q++;
        if (q == d2 || q >= end || *q != 'H')
            continue;
        best = digits;
        best_len = (size_t)(q - digits);
    }
    if (!best || best_len >= sizeof buf)
        return NULL;
    memcpy(buf, best, best_len);
    buf[best_len] = 0;
    return buf;
}
