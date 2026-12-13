#ifndef AXON_BUFFER_IMPL_H
#define AXON_BUFFER_IMPL_H

#include "axon/buffer.h"

struct buffer;

/* Load path (NULL = unnamed). Never NULL except on OOM; read errors become
 * diagnostics and an empty one-line buffer. */
struct buffer *buffer_open(const char *path);
void buffer_free(struct buffer *b);
/* Called after every replace (for the kernel to emit buffer.changed). */
typedef void (*buffer_change_fn)(const struct axon_buffer_change *c, void *ud);
void buffer_on_change(struct buffer *b, buffer_change_fn fn, void *ud);
/* Service vtable; `self` is a struct buffer *, the only buffer id is 1. */
const struct axon_buffer_v1 *buffer_vtable(void);

#endif
