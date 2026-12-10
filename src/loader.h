#ifndef AXON_LOADER_H
#define AXON_LOADER_H

#include "axon/axon.h"
#include "config.h"

struct candidate {
    const struct axon_plugin_desc *desc;
    const char *file; /* basename; NULL for the kernel */
    int32_t priority; /* config override, else desc->priority */
    void *dl;         /* dlopen handle; NULL for the kernel */
};

/* Load every *.so in dir (sorted by filename). Skipped files become diagnostics.
 * *out is a malloc'd array (release with loader_free); returns its length.
 * A missing directory yields 0 with no diagnostic. */
size_t loader_discover(const char *dir, const struct config *cfg, struct candidate **out);
/* dlcloses every handle and frees the array from loader_discover. */
void loader_free(struct candidate *c, size_t n);

/* Settle conflicts, drop candidates with unmet deps, topologically sort the rest.
 * order must have room for n entries; returns how many were written. */
size_t loader_resolve(const struct candidate *c, size_t n, const struct config *cfg, size_t *order);

/* True when every dep (and wrap base) of c is provided by an already-initialised candidate. */
bool loader_deps_met(const struct candidate *c, const bool *inited, const struct candidate *all,
                     size_t n);

#endif
