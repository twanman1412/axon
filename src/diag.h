#ifndef AXON_DIAG_H
#define AXON_DIAG_H

#include <stdarg.h>
#include <stddef.h>

/* Open the log file (appending), creating parent directories. NULL = no log file. */
void diag_init(const char *log_path);

/* Drop all recorded diagnostics. */
void diag_reset(void);
/* Record a diagnostic (no trailing newline) and log it at WARN. */
void diag_add(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
size_t diag_count(void);
const char *diag_get(size_t i);
const char *const *diag_all(void);

/* Log line: "YYYY-MM-DDTHH:MM:SS LEVEL [source] message\n". */
void axlog(int level, const char *source, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));
void axlogv(int level, const char *source, const char *fmt, va_list ap);

/* Malloc'd one-line banner / multi-line summary; NULL when there are no diagnostics. */
char *diag_banner(const char *log_path);
char *diag_summary(const char *log_path);

/* XDG-based defaults; static storage, overwritten by the next call. */
const char *diag_default_log_path(void);
const char *diag_default_config_path(void);
const char *diag_default_plugin_dir(void);

#endif
