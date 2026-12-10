#ifndef AXON_VIEW_H
#define AXON_VIEW_H

#include <stddef.h>
#include <stdint.h>

#include "axon/axon.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AXON_VIEW_SERVICE "view"
#define AXON_VIEW_MAJOR 1
#define AXON_VIEW_MINOR 0

struct axon_view_v1 {
    uint32_t size;
    size_t (*top_line)(void *self);
    void (*set_top_line)(void *self, size_t n); /* clamped to [0, line_count-1] */
    uint32_t (*height)(void *self);
    uint32_t (*width)(void *self);
    void (*set_cursor)(void *self, axon_pos pos);
    void (*draw)(void *self, const struct axon_host *h, axon_region main); /* makes drawing wrappable */
};

#ifdef __cplusplus
}
#endif

#endif
