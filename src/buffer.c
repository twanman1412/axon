#define _POSIX_C_SOURCE 200809L
#include "buffer.h"
#include "diag.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct buffer {
    char *path;
    char *data;      /* whole file, NUL-terminated (len bytes + 1) */
    size_t len;
    size_t *starts;  /* byte offset of each line start */
    size_t nlines;   /* always >= 1 */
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

static bool index_lines(struct buffer *b) {
    size_t count = 1;
    for (const char *p = b->data, *e = p + b->len; (p = memchr(p, '\n', (size_t)(e - p))); p++)
        count++;
    /* A trailing newline terminates the last line rather than starting a new one. */
    if (b->len > 0 && b->data[b->len - 1] == '\n')
        count--;
    b->starts = malloc(count * sizeof *b->starts);
    if (!b->starts)
        return false;
    size_t n = 0, pos = 0;
    b->starts[n++] = 0;
    while (n < count) {
        const char *nl = memchr(b->data + pos, '\n', b->len - pos);
        pos = (size_t)(nl - b->data) + 1;
        b->starts[n++] = pos;
    }
    b->nlines = count;
    return true;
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
    size_t start = b->starts[n];
    size_t end = n + 1 < b->nlines ? b->starts[n + 1] - 1 : b->len;
    if (n + 1 == b->nlines && end > start && b->data[end - 1] == '\n')
        end--;
    return (struct axon_line){b->data + start, end - start};
}

const struct axon_buffer_v1 *buffer_vtable(void) {
    static const struct axon_buffer_v1 vt = {
        .size = sizeof(struct axon_buffer_v1),
        .current = vt_current,
        .path = vt_path,
        .line_count = vt_line_count,
        .line = vt_line,
    };
    return &vt;
}
