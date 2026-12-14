#define _GNU_SOURCE /* mkostemp */
#include "buffer.h"
#include "diag.h"
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* The text is held as its lines joined by '\n', with no terminator after the
 * last one; trailing_nl records whether saving should add it back. */
struct buffer {
    char *path;
    char *data;       /* lines joined by '\n', NUL-terminated (len bytes + 1) */
    size_t len;
    size_t *starts;   /* byte offset of each line start */
    size_t nlines;    /* always >= 1 */
    bool trailing_nl; /* end the file with '\n' on save (when not empty) */
    bool modified;
    buffer_change_fn on_change;
    void *on_change_ud;
};

static bool read_all(int fd, char **out, size_t *outlen) {
    size_t cap = 65536, len = 0;
    char *buf = malloc(cap);
    if (!buf)
        return false;
    for (;;) {
        if (len + 1 >= cap) {
            char *nb = realloc(buf, cap * 2);
            if (!nb) {
                free(buf);
                errno = ENOMEM;
                return false;
            }
            buf = nb;
            cap *= 2;
        }
        ssize_t n = read(fd, buf + len, cap - len - 1);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            int e = errno;
            free(buf);
            errno = e;
            return false;
        }
        if (n == 0)
            break;
        len += (size_t)n;
    }
    buf[len] = '\0';
    *out = buf;
    *outlen = len;
    return true;
}

/* (Re)build starts/nlines for data[0, len). On OOM nothing changes. */
static bool index_lines(struct buffer *b) {
    size_t count = 1;
    for (const char *p = b->data, *e = p + b->len; (p = memchr(p, '\n', (size_t)(e - p))); p++)
        count++;
    size_t *starts = malloc(count * sizeof *starts);
    if (!starts)
        return false;
    size_t n = 0;
    starts[n++] = 0;
    for (size_t i = 0; i < b->len; i++)
        if (b->data[i] == '\n')
            starts[n++] = i + 1;
    free(b->starts);
    b->starts = starts;
    b->nlines = count;
    return true;
}

static size_t line_end(const struct buffer *b, size_t n) {
    return n + 1 < b->nlines ? b->starts[n + 1] - 1 : b->len;
}

struct buffer *buffer_open(const char *path) {
    struct buffer *b = calloc(1, sizeof *b);
    if (!b)
        return NULL;
    if (path && !(b->path = strdup(path)))
        goto oom;

    if (path) {
        int fd = open(path, O_RDONLY | O_CLOEXEC);
        if (fd < 0) {
            if (errno != ENOENT)
                diag_add("cannot read %s: %s", path, strerror(errno));
        } else {
            if (!read_all(fd, &b->data, &b->len)) {
                if (errno == ENOMEM) {
                    close(fd);
                    goto oom;
                }
                diag_add("cannot read %s: %s", path, strerror(errno));
                b->data = NULL;
                b->len = 0;
            }
            close(fd);
        }
    }
    if (!b->data && !(b->data = calloc(1, 1)))
        goto oom;
    /* A trailing newline terminates the last line rather than starting a new
     * one. New and empty files get one too once they have text. */
    b->trailing_nl = b->len == 0 || b->data[b->len - 1] == '\n';
    if (b->len > 0 && b->data[b->len - 1] == '\n')
        b->data[--b->len] = '\0';
    if (!index_lines(b))
        goto oom;
    return b;
oom:
    buffer_free(b);
    return NULL;
}

void buffer_free(struct buffer *b) {
    if (!b)
        return;
    free(b->path);
    free(b->data);
    free(b->starts);
    free(b);
}

static axon_buffer_id vt_current(void *self) {
    (void)self;
    return 1;
}

static const char *vt_path(void *self, axon_buffer_id id) {
    return id == 1 ? ((struct buffer *)self)->path : NULL;
}

static size_t vt_line_count(void *self, axon_buffer_id id) {
    return id == 1 ? ((struct buffer *)self)->nlines : 1;
}

static struct axon_line vt_line(void *self, axon_buffer_id id, size_t n) {
    struct buffer *b = self;
    if (id != 1 || n >= b->nlines)
        return (struct axon_line){"", 0};
    return (struct axon_line){b->data + b->starts[n], line_end(b, n) - b->starts[n]};
}

static bool pos_valid(const struct buffer *b, axon_pos p) {
    return p.line < b->nlines && p.col <= line_end(b, p.line) - b->starts[p.line];
}

static int vt_replace(void *self, axon_buffer_id id, axon_pos from, axon_pos to, const char *utf8,
                      size_t len) {
    struct buffer *b = self;
    if (id != 1 || !pos_valid(b, from) || !pos_valid(b, to) || (len > 0 && !utf8) ||
        from.line > to.line || (from.line == to.line && from.col > to.col))
        return AXON_ERR;
    size_t a = b->starts[from.line] + from.col, z = b->starts[to.line] + to.col;
    if (len > SIZE_MAX - 1 - (b->len - (z - a)))
        return AXON_ERR;
    size_t nlen = b->len - (z - a) + len;
    /* A fresh copy: utf8 may point into data (a line passed back in). */
    char *nd = malloc(nlen + 1);
    if (!nd)
        return AXON_ERR;
    memcpy(nd, b->data, a);
    if (len)
        memcpy(nd + a, utf8, len);
    memcpy(nd + a + len, b->data + z, b->len - z + 1); /* with the NUL */
    char *od = b->data;
    size_t olen = b->len;
    b->data = nd;
    b->len = nlen;
    if (!index_lines(b)) {
        b->data = od;
        b->len = olen;
        free(nd);
        return AXON_ERR;
    }
    free(od);
    b->modified = true;

    struct axon_buffer_change c = {.id = id, .from = from, .old_to = to, .new_to = from};
    for (size_t i = 0; i < len; i++) {
        if (utf8[i] == '\n') {
            c.new_to.line++;
            c.new_to.col = 0;
        } else {
            c.new_to.col++;
        }
    }
    if (b->on_change)
        b->on_change(&c, b->on_change_ud);
    return AXON_OK;
}

static bool write_all(int fd, const char *p, size_t n) {
    while (n > 0) {
        ssize_t w = write(fd, p, n);
        if (w < 0) {
            if (errno == EINTR)
                continue;
            return false;
        }
        p += w;
        n -= (size_t)w;
    }
    return true;
}

/* Write to a temporary file next to the target, then rename it over the target
 * (through symlinks), keeping the target's permissions. */
static int vt_save(void *self, axon_buffer_id id) {
    struct buffer *b = self;
    if (id != 1 || !b->path) {
        errno = EINVAL;
        return AXON_ERR;
    }
    char *target = realpath(b->path, NULL);
    if (!target && errno != ENOENT)
        return AXON_ERR;
    if (!target && !(target = strdup(b->path)))
        return AXON_ERR;
    size_t tl = strlen(target);
    char *tmp = malloc(tl + sizeof ".axon-XXXXXX");
    if (!tmp) {
        free(target);
        return AXON_ERR;
    }
    memcpy(tmp, target, tl);
    memcpy(tmp + tl, ".axon-XXXXXX", sizeof ".axon-XXXXXX");
    int fd = mkostemp(tmp, O_CLOEXEC);
    if (fd < 0) {
        int e = errno;
        free(tmp);
        free(target);
        errno = e;
        return AXON_ERR;
    }
    struct stat st;
    if (stat(target, &st) == 0) {
        if (fchown(fd, st.st_uid, st.st_gid) != 0) {
            /* best effort: keep going with our own ownership */
        }
        fchmod(fd, st.st_mode & 07777);
    } else {
        mode_t mask = umask(0);
        umask(mask);
        fchmod(fd, 0666 & ~mask);
    }
    bool ok = write_all(fd, b->data, b->len) &&
              (b->len == 0 || !b->trailing_nl || write_all(fd, "\n", 1)) && fsync(fd) == 0;
    int e = errno;
    if (close(fd) != 0 && ok) {
        ok = false;
        e = errno;
    }
    if (ok && rename(tmp, target) != 0) {
        ok = false;
        e = errno;
    }
    if (!ok)
        unlink(tmp);
    free(tmp);
    free(target);
    if (!ok) {
        errno = e;
        return AXON_ERR;
    }
    b->modified = false;
    return AXON_OK;
}

static bool vt_modified(void *self, axon_buffer_id id) {
    return id == 1 && ((struct buffer *)self)->modified;
}

void buffer_on_change(struct buffer *b, buffer_change_fn fn, void *ud) {
    b->on_change = fn;
    b->on_change_ud = ud;
}

const struct axon_buffer_v1 *buffer_vtable(void) {
    static const struct axon_buffer_v1 vt = {
        .size = sizeof(struct axon_buffer_v1),
        .current = vt_current,
        .path = vt_path,
        .line_count = vt_line_count,
        .line = vt_line,
        .replace = vt_replace,
        .save = vt_save,
        .modified = vt_modified,
    };
    return &vt;
}
