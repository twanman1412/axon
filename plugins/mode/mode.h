#ifndef AXON_MODE_H
#define AXON_MODE_H

#include <stdint.h>

#include "axon/axon.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AXON_MODE_SERVICE "mode"
#define AXON_MODE_MAJOR 1
#define AXON_MODE_MINOR 0

/* Longest mode name, in bytes. A name is 1..AXON_MODE_NAME_MAX of [a-z0-9_-]. */
#define AXON_MODE_NAME_MAX 31

struct axon_mode_v1 {
    uint32_t size;
    const char *(*current)(void *self); /* valid until the next set */
    /* AXON_OK (also when name is already current), AXON_ERR for an invalid name.
     * A change emits AXON_MODE_EVENT_CHANGED. */
    int (*set)(void *self, const char *name);
};

/* After the mode changed. Payload: const char * (the new name). */
#define AXON_MODE_EVENT_CHANGED "mode.changed"

/* Every `key` event is re-emitted as "mode.<current>.key" with the same payload
 * (const struct axon_key_event *); its result is the `key` handler's result, so
 * a key no mode handler consumes falls through to lower priorities and the
 * kernel. Build the name with AXON_MODE_KEY_EVENT("normal") for literals. */
#define AXON_MODE_KEY_EVENT(name) "mode." name ".key"

#ifdef __cplusplus
}
#endif

#endif
