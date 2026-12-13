#ifndef AXON_CURSOR_LOGIC_H
#define AXON_CURSOR_LOGIC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "axon/axon.h"
#include "axon/buffer.h"

struct cursor_state {
    axon_pos pos;
    size_t want;   /* preferred column, in codepoints */
    bool past_end; /* the cursor may sit after the last character */
};

/* dl lines first, then dc codepoints; both clamped to the buffer. */
void cursor_move(struct cursor_state *s, const struct axon_buffer_v1 *b, void *bself,
                 axon_buffer_id id, int64_t dl, int64_t dc);
/* Clamps p like cursor_move and sets want to the resulting column. */
void cursor_set(struct cursor_state *s, const struct axon_buffer_v1 *b, void *bself,
                axon_buffer_id id, axon_pos p);
/* Where position p ends up after a buffer change: text that was [from, old_to)
 * is now [from, new_to). A position at or after old_to moves with the text
 * after it; one inside the replaced range goes to from. */
axon_pos cursor_shift(axon_pos p, const struct axon_buffer_change *c);
/* New top line that keeps `line` visible in a view of `height` rows. */
size_t cursor_scroll(size_t top, uint32_t height, size_t line);
/* Number of codepoints in s[0, byte_col). */
size_t cursor_codepoint_index(const char *s, size_t len, size_t byte_col);

#endif
