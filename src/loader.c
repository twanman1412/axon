#include "loader.h"

#include "diag.h"

#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The smallest descriptor this kernel understands: through `deinit`, the last
 * member of ABI 0.1. It stays fixed as the struct grows. */
#define DESC_MIN_SIZE                                                                     \
    (offsetof(struct axon_plugin_desc, deinit) + sizeof(((struct axon_plugin_desc *)0)->deinit))

#define DECLS(list) for (const struct axon_service_decl *d = (list); d && d->name; d++)

static bool decl_is(const struct axon_service_decl *d, const char *name, uint32_t major) {
    return d->major == major && strcmp(d->name, name) == 0;
}

/* Does c provide or replace name v<major> with minor >= min_minor? */
static bool offers(const struct candidate *c, const char *name, uint32_t major, uint32_t min_minor) {
    DECLS(c->desc->provides) if (decl_is(d, name, major) && d->minor >= min_minor) return true;
    DECLS(c->desc->replaces) if (decl_is(d, name, major) && d->minor >= min_minor) return true;
    return false;
}

static bool provides_only(const struct candidate *c, const char *name, uint32_t major) {
    DECLS(c->desc->provides) if (decl_is(d, name, major)) return true;
    return false;
}

static bool is_so(const char *name) {
    size_t len = strlen(name);
    return len > 3 && strcmp(name + len - 3, ".so") == 0;
}

static int cmp_names(const void *a, const void *b) {
    return strcmp(*(char *const *)a, *(char *const *)b);
}

size_t loader_discover(const char *dir, const struct config *cfg, struct candidate **out) {
    *out = NULL;
    DIR *dp = opendir(dir);
    if (!dp)
        return 0;
    char **names = NULL;
    size_t nnames = 0, cap = 0;
    struct dirent *e;
    while ((e = readdir(dp))) {
        if (!is_so(e->d_name))
            continue;
        if (nnames == cap) {
            size_t ncap = cap ? cap * 2 : 8;
            char **tmp = realloc(names, ncap * sizeof *names);
            if (!tmp)
                break;
            names = tmp;
            cap = ncap;
        }
        char *dup = strdup(e->d_name);
        if (!dup)
            break;
        names[nnames++] = dup;
    }
    closedir(dp);
    if (nnames > 1)
        qsort(names, nnames, sizeof *names, cmp_names);

    struct candidate *res = calloc(nnames ? nnames : 1, sizeof *res);
    size_t n = 0;
    for (size_t i = 0; res && i < nnames; i++) {
        const char *file = names[i];
        size_t plen = strlen(dir) + strlen(file) + 2;
        char *path = malloc(plen);
        if (!path)
            continue;
        snprintf(path, plen, "%s/%s", dir, file);
        void *dl = dlopen(path, RTLD_NOW | RTLD_LOCAL);
        free(path);
        if (!dl) {
            const char *err = dlerror();
            diag_add("%s skipped: cannot load: %s", file, err ? err : "unknown error");
            continue;
        }
        const struct axon_plugin_desc *desc = dlsym(dl, "axon_plugin");
        if (!desc) {
            diag_add("%s skipped: not an axon plugin", file);
            dlclose(dl);
            continue;
        }
        if (desc->size < DESC_MIN_SIZE) {
            diag_add("%s skipped: bad descriptor size", file);
            dlclose(dl);
            continue;
        }
        if (desc->abi_major != AXON_ABI_MAJOR || desc->abi_minor > AXON_ABI_MINOR) {
            diag_add("%s skipped: built for ABI %u.%u, axon has %u.%u", file, desc->abi_major,
                     desc->abi_minor, AXON_ABI_MAJOR, AXON_ABI_MINOR);
            dlclose(dl);
            continue;
        }
        char section[256];
        snprintf(section, sizeof section, "plugin.%s", desc->name);
        const char *enabled = config_get(cfg, section, "enabled");
        if (enabled && strcmp(enabled, "false") == 0) {
            dlclose(dl);
            continue;
        }
        bool dup = false;
        for (size_t j = 0; j < n; j++)
            if (strcmp(res[j].desc->name, desc->name) == 0)
                dup = true;
        if (dup) {
            diag_add("%s skipped: duplicate plugin name %s", file, desc->name);
            dlclose(dl);
            continue;
        }
        int32_t prio = desc->priority;
        const char *pv = config_get(cfg, section, "priority");
        if (pv) {
            char *end;
            errno = 0;
            long v = strtol(pv, &end, 10);
            if (*pv && !*end && errno == 0 && v >= INT32_MIN && v <= INT32_MAX)
                prio = (int32_t)v;
            else
                diag_add("config: %s priority is not a number", section);
        }
        res[n].desc = desc;
        res[n].file = strdup(file);
        res[n].priority = prio;
        res[n].dl = dl;
        n++;
    }
    for (size_t i = 0; i < nnames; i++)
        free(names[i]);
    free(names);
    if (n == 0) {
        free(res);
        res = NULL;
    }
    *out = res;
    return n;
}

void loader_free(struct candidate *c, size_t n) {
    for (size_t i = 0; i < n; i++) {
        free((char *)c[i].file);
        if (c[i].dl)
            dlclose(c[i].dl);
    }
    free(c);
}

/* Settle conflicts among provides (kind 0) or replaces (kind 1). */
static void settle(const struct candidate *c, size_t n, const struct config *cfg, bool *alive,
                   int kind) {
    bool *snap = malloc(n);
    if (!snap)
        return;
    memcpy(snap, alive, n);
    for (size_t i = 0; i < n; i++) {
        if (!snap[i])
            continue;
        const struct axon_service_decl *list = kind ? c[i].desc->replaces : c[i].desc->provides;
        bool lost = false;
        for (const struct axon_service_decl *d = list; d && d->name && !lost; d++) {
            /* contenders: snap'd candidates declaring the same (name, major) */
            int32_t top = INT32_MIN;
            size_t ncont = 0, first_top = n, other_top = n, ntop = 0, cfgwin = n;
            char key[256];
            snprintf(key, sizeof key, "service.%s", d->name);
            const char *want = config_get(cfg, "conflicts", key);
            for (size_t j = 0; j < n; j++) {
                if (!snap[j])
                    continue;
                const struct axon_service_decl *lj = kind ? c[j].desc->replaces : c[j].desc->provides;
                bool has = false;
                for (const struct axon_service_decl *e = lj; e && e->name; e++)
                    if (decl_is(e, d->name, d->major))
                        has = true;
                if (!has)
                    continue;
                if (ncont == 0 || c[j].priority > top)
                    top = c[j].priority;
                ncont++;
                if (want && strcmp(want, c[j].desc->name) == 0 && cfgwin == n)
                    cfgwin = j;
            }
            if (ncont < 2)
                continue;
            for (size_t j = 0; j < n; j++) {
                if (!snap[j] || c[j].priority != top)
                    continue;
                const struct axon_service_decl *lj = kind ? c[j].desc->replaces : c[j].desc->provides;
                bool has = false;
                for (const struct axon_service_decl *e = lj; e && e->name; e++)
                    if (decl_is(e, d->name, d->major))
                        has = true;
                if (!has)
                    continue;
                ntop++;
                if (first_top == n)
                    first_top = j;
                else if (other_top == n && j != i)
                    other_top = j;
            }
            if (cfgwin != n) {
                if (cfgwin != i) {
                    diag_add("%s skipped: conflicts with %s over %s v%u", c[i].desc->name,
                             c[cfgwin].desc->name, d->name, d->major);
                    lost = true;
                }
            } else if (ntop > 1 && c[i].priority == top) {
                size_t other = (first_top == i) ? other_top : first_top;
                diag_add("%s skipped: tie with %s over %s v%u", c[i].desc->name,
                         c[other].desc->name, d->name, d->major);
                lost = true;
            } else if (c[i].priority != top) {
                diag_add("%s skipped: conflicts with %s over %s v%u", c[i].desc->name,
                         c[first_top].desc->name, d->name, d->major);
                lost = true;
            }
        }
        if (lost)
            alive[i] = false;
    }
    free(snap);
}

/* Is there a live candidate other than i offering the service? */
static bool alive_offer(const struct candidate *c, size_t n, const bool *alive, size_t i,
                        const struct axon_service_decl *d, bool use_minor) {
    for (size_t j = 0; j < n; j++)
        if (alive[j] && j != i && offers(&c[j], d->name, d->major, use_minor ? d->minor : 0))
            return true;
    return false;
}

size_t loader_resolve(const struct candidate *c, size_t n, const struct config *cfg, size_t *order) {
    if (n == 0)
        return 0;
    bool *alive = malloc(n);
    bool *done = calloc(n, 1);
    bool *edge = calloc(n * n, 1);
    size_t *indeg = calloc(n, sizeof *indeg);
    if (!alive || !done || !edge || !indeg) {
        free(alive);
        free(done);
        free(edge);
        free(indeg);
        return 0;
    }
    memset(alive, 1, n);

    settle(c, n, cfg, alive, 0);
    settle(c, n, cfg, alive, 1);

    for (bool changed = true; changed;) {
        changed = false;
        for (size_t i = 0; i < n; i++) {
            if (!alive[i])
                continue;
            const struct axon_service_decl *missing = NULL;
            DECLS(c[i].desc->deps) if (!missing && !alive_offer(c, n, alive, i, d, true)) missing = d;
            DECLS(c[i].desc->wraps) if (!missing && !alive_offer(c, n, alive, i, d, false)) missing = d;
            if (missing) {
                diag_add("%s skipped: %s v%u missing", c[i].desc->name, missing->name,
                         missing->major);
                alive[i] = false;
                changed = true;
            }
        }
    }

    /* Edges: provider -> dependent, provider -> replacer, base -> wrapper. */
    for (size_t i = 0; i < n; i++) {
        if (!alive[i])
            continue;
        for (size_t j = 0; j < n; j++) {
            if (!alive[j] || j == i)
                continue;
            bool e = false;
            DECLS(c[i].desc->deps) if (offers(&c[j], d->name, d->major, d->minor)) e = true;
            DECLS(c[i].desc->replaces) if (provides_only(&c[j], d->name, d->major)) e = true;
            DECLS(c[i].desc->wraps) if (offers(&c[j], d->name, d->major, 0)) e = true;
            if (e && !edge[j * n + i]) {
                edge[j * n + i] = true;
                indeg[i]++;
            }
        }
    }

    size_t count = 0;
    for (;;) {
        size_t best = n;
        for (size_t i = 0; i < n; i++) {
            if (!alive[i] || done[i] || indeg[i] != 0)
                continue;
            if (best == n || c[i].priority < c[best].priority ||
                (c[i].priority == c[best].priority &&
                 strcmp(c[i].desc->name, c[best].desc->name) < 0))
                best = i;
        }
        if (best == n)
            break;
        done[best] = true;
        order[count++] = best;
        for (size_t k = 0; k < n; k++)
            if (edge[best * n + k])
                indeg[k]--;
    }
    for (size_t i = 0; i < n; i++)
        if (alive[i] && !done[i])
            diag_add("%s skipped: dependency cycle", c[i].desc->name);

    free(alive);
    free(done);
    free(edge);
    free(indeg);
    return count;
}

bool loader_deps_met(const struct candidate *c, const bool *inited, const struct candidate *all,
                     size_t n) {
    DECLS(c->desc->deps) {
        bool ok = false;
        for (size_t j = 0; j < n && !ok; j++)
            ok = inited[j] && &all[j] != c && offers(&all[j], d->name, d->major, d->minor);
        if (!ok)
            return false;
    }
    DECLS(c->desc->wraps) {
        bool ok = false;
        for (size_t j = 0; j < n && !ok; j++)
            ok = inited[j] && &all[j] != c && offers(&all[j], d->name, d->major, 0);
        if (!ok)
            return false;
    }
    return true;
}
