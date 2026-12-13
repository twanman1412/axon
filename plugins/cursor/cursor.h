#ifndef AXON_CURSOR_H
#define AXON_CURSOR_H

#include <stdbool.h>
#include <stdint.h>

#include "axon/axon.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AXON_CURSOR_SERVICE "cursor"
#define AXON_CURSOR_MAJOR 1
#define AXON_CURSOR_MINOR 1

struct axon_cursor_v1 {
    uint32_t size;
    axon_pos (*get)(void *self);
    void (*set)(void *self, axon_pos p);                     /* clamps like move */
    void (*move)(void *self, int64_t dlines, int64_t dchars); /* vertical first, then horizontal */
    /* 1.1 */
    /* Let the cursor sit after a line's last character (insert mode). Turning
     * it off moves a cursor at a line end back onto the last character. */
    void (*set_past_end)(void *self, bool allow);
};

#define AXON_CURSOR_EVENT_MOVED "cursor.moved" /* payload: const axon_pos * */

#ifdef __cplusplus
}
#endif

#endif
