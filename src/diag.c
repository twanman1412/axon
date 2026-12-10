#define _POSIX_C_SOURCE 200809L
#include "diag.h"
#include <axon/axon.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

static FILE *log_file;
static char **msgs;
static size_t nmsgs, capmsgs;

static void mkdir_parents(const char *path) {
    char *p = strdup(path);
    if (!p)
        return;
    for (char *s = p + 1; *s; s++) {
        if (*s == '/') {
            *s = '\0';
            if (mkdir(p, 0755) != 0 && errno != EEXIST) {
                free(p);
                return;
            }
            *s = '/';
        }
    }
    free(p);
}

void diag_init(const char *log_path) {
    if (log_file) {
        fclose(log_file);
        log_file = NULL;
    }
    if (!log_path)
        return;
    mkdir_parents(log_path);
    log_file = fopen(log_path, "a");
}

void axlogv(int level, const char *source, const char *fmt, va_list ap) {
    static const char *const names[] = {"DEBUG", "INFO", "WARN", "ERROR"};
    if (!log_file)
        return;
    if (level < AXON_LOG_DEBUG || level > AXON_LOG_ERROR)
        level = AXON_LOG_ERROR;
    time_t now = time(NULL);
    struct tm tm;
    char ts[32] = "0000-00-00T00:00:00";
    if (localtime_r(&now, &tm))
        strftime(ts, sizeof ts, "%Y-%m-%dT%H:%M:%S", &tm);
    fprintf(log_file, "%s %s [%s] ", ts, names[level], source ? source : "?");
    vfprintf(log_file, fmt, ap);
    fputc('\n', log_file);
    fflush(log_file);
}

void axlog(int level, const char *source, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    axlogv(level, source, fmt, ap);
    va_end(ap);
}

void diag_reset(void) {
    for (size_t i = 0; i < nmsgs; i++)
        free(msgs[i]);
    nmsgs = 0;
}

void diag_add(const char *fmt, ...) {
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    char *m = n >= 0 ? malloc((size_t)n + 1) : NULL;
    if (!m) {
        va_end(ap2);
        return;
    }
    vsnprintf(m, (size_t)n + 1, fmt, ap2);
    va_end(ap2);
    if (nmsgs == capmsgs) {
        size_t nc = capmsgs ? capmsgs * 2 : 8;
        char **nm = realloc(msgs, nc * sizeof *nm);
        if (!nm) {
            free(m);
            return;
        }
        msgs = nm;
        capmsgs = nc;
    }
    msgs[nmsgs++] = m;
    axlog(AXON_LOG_WARN, "diag", "%s", m);
}

size_t diag_count(void) { return nmsgs; }
const char *diag_get(size_t i) { return i < nmsgs ? msgs[i] : NULL; }
const char *const *diag_all(void) { return (const char *const *)msgs; }

char *diag_banner(const char *log_path) {
    if (nmsgs == 0)
        return NULL;
    const char *see = log_path ? log_path : "(no log file)";
    int n = snprintf(NULL, 0, "axon: %zu plugin problem%s (%s), see %s", nmsgs,
                     nmsgs == 1 ? "" : "s", msgs[0], see);
    char *b = malloc((size_t)n + 1);
    if (b)
        snprintf(b, (size_t)n + 1, "axon: %zu plugin problem%s (%s), see %s", nmsgs,
                 nmsgs == 1 ? "" : "s", msgs[0], see);
    return b;
}

char *diag_summary(const char *log_path) {
    if (nmsgs == 0)
        return NULL;
    const char *see = log_path ? log_path : "(no log file)";
    size_t cap = 64 + strlen(see);
    for (size_t i = 0; i < nmsgs; i++)
        cap += strlen(msgs[i]) + 6;
    char *s = malloc(cap);
    if (!s)
        return NULL;
    size_t off = (size_t)snprintf(s, cap, "axon: %zu plugin problem%s:\n", nmsgs,
                                  nmsgs == 1 ? "" : "s");
    for (size_t i = 0; i < nmsgs; i++)
        off += (size_t)snprintf(s + off, cap - off, "  - %s\n", msgs[i]);
    snprintf(s + off, cap - off, "see %s\n", see);
    return s;
}

static const char *xdg_path(const char *env, const char *fallback, const char *tail) {
    static char buf[PATH_MAX];
    const char *base = getenv(env);
    const char *home = getenv("HOME");
    if (base && *base)
        snprintf(buf, sizeof buf, "%s/axon/%s", base, tail);
    else
        snprintf(buf, sizeof buf, "%s/%s/axon/%s", home && *home ? home : "", fallback,
                 tail);
    return buf;
}

const char *diag_default_log_path(void) {
    return xdg_path("XDG_STATE_HOME", ".local/state", "axon.log");
}
const char *diag_default_config_path(void) {
    return xdg_path("XDG_CONFIG_HOME", ".config", "config");
}
const char *diag_default_plugin_dir(void) {
    return xdg_path("XDG_CONFIG_HOME", ".config", "plugins");
}
