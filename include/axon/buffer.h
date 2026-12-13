#ifndef AXON_BUFFER_H
#define AXON_BUFFER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "axon/axon.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AXON_BUFFER_SERVICE "buffer"
#define AXON_BUFFER_MAJOR 1
#define AXON_BUFFER_MINOR 1

typedef uint32_t axon_buffer_id;
struct axon_line {
    const char *utf8;
    size_t len;
};

/* A line's bytes stay valid until the next edit of its buffer. */
struct axon_buffer_v1 {
    uint32_t size;
    axon_buffer_id (*current)(void *self);
    const char *(*path)(void *self, axon_buffer_id id);                /* NULL if unnamed */
    size_t (*line_count)(void *self, axon_buffer_id id);               /* always >= 1 */
    struct axon_line (*line)(void *self, axon_buffer_id id, size_t n); /* out of range -> {"", 0} */
    /* 1.1 */
    /* Replace the text in [from, to) with len bytes at utf8 ('\n' splits lines).
     * from == to inserts; len == 0 deletes. AXON_ERR when from > to, a line is
     * out of range or a col is past its line's end. Emits AXON_BUFFER_EVENT_CHANGED. */
    int (*replace)(void *self, axon_buffer_id id, axon_pos from, axon_pos to, const char *utf8,
                   size_t len);
    /* Write the buffer to its path. AXON_ERR when unnamed or the write fails. */
    int (*save)(void *self, axon_buffer_id id);
    bool (*modified)(void *self, axon_buffer_id id); /* changed since loaded or saved */
};

/* After every replace. The text that was [from, old_to) is now [from, new_to). */
struct axon_buffer_change {
    axon_buffer_id id;
    axon_pos from, old_to, new_to;
};
#define AXON_BUFFER_EVENT_CHANGED "buffer.changed" /* const struct axon_buffer_change * */

#ifdef __cplusplus
}
#endif

#endif
