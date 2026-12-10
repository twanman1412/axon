#ifndef AXON_LAYOUT_H
#define AXON_LAYOUT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "axon/axon.h"
#include "grid.h"

struct config;

struct layout_claim {
    axon_region id;
    const char *owner;
    int32_t priority;
    uint64_t seq;
    struct axon_region_spec spec;
};

struct layout_out {
    struct rect rect; /* {0,0,0,0} when the region gets no space */
    bool lost;        /* lost an absolute-row conflict */
};

/* out[i] corresponds to claims[i]; cfg may be NULL. *main_area is the leftover area for the
 * text view. Draw order: main, edge regions, absolute rows. */
void layout_compute(uint32_t rows, uint32_t cols, const struct layout_claim *claims, size_t n,
                    const struct config *cfg, struct layout_out *out, struct rect *main_area);

/* Forget which (loser, row) conflicts were already reported. */
void layout_reset_diag(void);

#endif
