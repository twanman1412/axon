#ifndef AXON_BUFFER_H
#define AXON_BUFFER_H

#include <stddef.h>
#include <stdint.h>

#include "axon/axon.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AXON_BUFFER_SERVICE "buffer"
#define AXON_BUFFER_MAJOR 1
#define AXON_BUFFER_MINOR 0

typedef uint32_t axon_buffer_id;
struct axon_line {
    const char *utf8;
    size_t len;
};

struct axon_buffer_v1 {
    uint32_t size;
    axon_buffer_id (*current)(void *self);
    const char *(*path)(void *self, axon_buffer_id id);                /* NULL if unnamed */
    size_t (*line_count)(void *self, axon_buffer_id id);               /* always >= 1 */
    struct axon_line (*line)(void *self, axon_buffer_id id, size_t n); /* out of range -> {"", 0} */
};

#ifdef __cplusplus
}
#endif

#endif
