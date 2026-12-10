#ifndef AXON_KEYS_H
#define AXON_KEYS_H

#include <stdbool.h>
#include <stddef.h>

#include "axon/axon.h"

#define KEYDEC_ESC_TIMEOUT_MS 25

/* Incremental terminal input decoder. A zero-initialized struct is valid.
 * buf is the inline storage (a minimum, not a limit): when more bytes are
 * pending, they move to a heap buffer released by keydec_free. */
struct keydec {
    unsigned char buf[32];
    size_t len;
    unsigned char *heap; /* NULL while the inline buf is in use */
    size_t cap;          /* capacity of heap */
};

/* Append n bytes and decode up to cap keys into out. Undecoded bytes stay
 * buffered; call again with n == 0 to drain. Returns the number of keys. */
size_t keydec_feed(struct keydec *d, const unsigned char *bytes, size_t n,
                   struct axon_key_event *out, size_t cap);

/* True if bytes are buffered (an incomplete sequence, or undrained keys). */
bool keydec_pending(const struct keydec *d);

/* Force out pending bytes: a lone ESC is ESC, an incomplete escape sequence
 * is ALT + its second byte, an incomplete UTF-8 sequence is U+FFFD. */
size_t keydec_flush(struct keydec *d, struct axon_key_event *out, size_t cap);

void keydec_free(struct keydec *d);

#endif
