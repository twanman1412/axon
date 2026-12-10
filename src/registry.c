#include "registry.h"
#include "config.h"
#include "diag.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* One layer of a service chain: the base or a wrapper. */
struct layer {
    const struct owner *owner;
    int32_t priority;
    const void *vtable;
    void *self;
    struct axon_service_ref *next; /* wrappers only: ref to the layer below */
};

struct service {
    char *name;
    uint32_t major, minor;
    struct layer *layers; /* [0] = base (when has_base), then wrappers innermost -> outermost */
    size_t nlayers, cap;
    bool has_base, replaced, has_prev;
    struct layer prev_base; /* the base a replace displaced (when replaced) */
    uint32_t prev_minor;
    struct axon_service_ref *head; /* returned by reg_get; holds the outermost layer */
};

struct command {
    char *name;
    const struct owner *owner;
    axon_command_fn fn;
    void *ud;
};

struct sub {
    const struct owner *owner;
    axon_event_fn fn;
    void *ud;
};

struct event {
    char *name;
    struct sub *subs; /* priority desc, then subscription order */
    size_t n, cap;
};

struct registry {
    const struct config *cfg;
    struct service **svcs;
    size_t nsvcs, capsvcs;
    struct command *cmds;
    size_t ncmds, capcmds;
    struct event **evs;
    size_t nevs, capevs;
};

static char *dup_str(const char *s) {
    size_t n = strlen(s) + 1;
    char *p = malloc(n);
    if (p)
        memcpy(p, s, n);
    return p;
}

static bool grow(void **arr, size_t *cap, size_t n, size_t elem) {
    if (n < *cap)
        return true;
    size_t nc = *cap ? *cap * 2 : 4;
    void *p = realloc(*arr, nc * elem);
    if (!p)
        return false;
    *arr = p;
    *cap = nc;
    return true;
}

struct registry *registry_new(const struct config *cfg) {
    struct registry *r = calloc(1, sizeof *r);
    if (r)
        r->cfg = cfg;
    return r;
}

void registry_free(struct registry *r) {
    if (!r)
        return;
    for (size_t i = 0; i < r->nsvcs; i++) {
        struct service *s = r->svcs[i];
        for (size_t j = 0; j < s->nlayers; j++)
            free(s->layers[j].next);
        free(s->layers);
        free(s->head);
        free(s->name);
        free(s);
    }
    free(r->svcs);
    for (size_t i = 0; i < r->ncmds; i++)
        free(r->cmds[i].name);
    free(r->cmds);
    for (size_t i = 0; i < r->nevs; i++) {
        free(r->evs[i]->name);
        free(r->evs[i]->subs);
        free(r->evs[i]);
    }
    free(r->evs);
    free(r);
}

/* ---- services ---- */

static struct service *svc_find(struct registry *r, const char *name, uint32_t major) {
    for (size_t i = 0; i < r->nsvcs; i++)
        if (r->svcs[i]->major == major && strcmp(r->svcs[i]->name, name) == 0)
            return r->svcs[i];
    return NULL;
}

static struct service *svc_create(struct registry *r, const char *name, uint32_t major) {
    if (!grow((void **)&r->svcs, &r->capsvcs, r->nsvcs, sizeof *r->svcs))
        return NULL;
    struct service *s = calloc(1, sizeof *s);
    if (!s)
        return NULL;
    s->name = dup_str(name);
    s->head = calloc(1, sizeof *s->head);
    if (!s->name || !s->head) {
        free(s->name);
        free(s->head);
        free(s);
        return NULL;
    }
    s->major = major;
    r->svcs[r->nsvcs++] = s;
    return s;
}

/* Rewrite every ref of the chain from the layer data. */
static void svc_relink(struct service *s) {
    for (size_t i = 1; i < s->nlayers; i++) {
        s->layers[i].next->vtable = s->layers[i - 1].vtable;
        s->layers[i].next->self = s->layers[i - 1].self;
    }
    if (s->nlayers) {
        s->head->vtable = s->layers[s->nlayers - 1].vtable;
        s->head->self = s->layers[s->nlayers - 1].self;
    }
}

static bool svc_reserve(struct service *s) {
    return grow((void **)&s->layers, &s->cap, s->nlayers, sizeof *s->layers);
}

static int svc_set_base(struct registry *r, const struct owner *o, const char *name, uint32_t major,
                        uint32_t minor, const void *vt, void *self, bool replacing) {
    if (!r || !o || !name || !vt)
        return AXON_ERR;
    struct service *s = svc_find(r, name, major);
    if (s && s->has_base && (!replacing || s->replaced))
        return AXON_ERR_CONFLICT;
    if (!s) {
        s = svc_create(r, name, major);
        if (!s)
            return AXON_ERR;
    }
    struct layer base = {o, o->priority, vt, self, NULL};
    if (s->has_base) {
        if (replacing) {
            s->prev_base = s->layers[0];
            s->prev_minor = s->minor;
            s->has_prev = true;
        }
        s->layers[0] = base;
    } else {
        /* no wrappers can exist without a base, so the chain is empty here */
        if (!svc_reserve(s))
            return AXON_ERR;
        s->layers[s->nlayers++] = base;
        s->has_base = true;
    }
    s->replaced = replacing;
    s->minor = minor;
    svc_relink(s);
    return AXON_OK;
}

int reg_provide(struct registry *r, const struct owner *o, const char *name, uint32_t major,
                uint32_t minor, const void *vt, void *self) {
    return svc_set_base(r, o, name, major, minor, vt, self, false);
}

int reg_replace(struct registry *r, const struct owner *o, const char *name, uint32_t major,
                uint32_t minor, const void *vt, void *self) {
    return svc_set_base(r, o, name, major, minor, vt, self, true);
}

const struct axon_service_ref *reg_wrap(struct registry *r, const struct owner *o, const char *name,
                                        uint32_t major, const void *vt, void *self) {
    if (!r || !o || !name || !vt)
        return NULL;
    struct service *s = svc_find(r, name, major);
    if (!s || !s->has_base || !svc_reserve(s))
        return NULL;
    struct axon_service_ref *next = calloc(1, sizeof *next);
    if (!next)
        return NULL;
    /* after the base and every wrapper of priority <= ours (equal: earlier is inner) */
    size_t pos = s->nlayers;
    while (pos > 1 && s->layers[pos - 1].priority > o->priority)
        pos--;
    memmove(&s->layers[pos + 1], &s->layers[pos], (s->nlayers - pos) * sizeof *s->layers);
    s->layers[pos] = (struct layer){o, o->priority, vt, self, next};
    s->nlayers++;
    svc_relink(s);
    return next;
}

const struct axon_service_ref *reg_get(struct registry *r, const char *name, uint32_t major,
                                       uint32_t min_minor) {
    if (!r || !name)
        return NULL;
    struct service *s = svc_find(r, name, major);
    if (!s || !s->has_base || s->minor < min_minor)
        return NULL;
    return s->head;
}

const struct owner *reg_head_owner(struct registry *r, const char *name, uint32_t major) {
    if (!r || !name)
        return NULL;
    struct service *s = svc_find(r, name, major);
    if (!s || !s->has_base || s->nlayers == 0)
        return NULL;
    return s->layers[s->nlayers - 1].owner;
}

/* ---- commands ---- */

static struct command *cmd_find(struct registry *r, const char *name) {
    for (size_t i = 0; i < r->ncmds; i++)
        if (strcmp(r->cmds[i].name, name) == 0)
            return &r->cmds[i];
    return NULL;
}

/* True when the new claimant should take the name from the current holder. */
static bool cmd_new_wins(const struct registry *r, const char *name, const struct owner *cur,
                         const struct owner *nw) {
    if (r->cfg) {
        char key[256];
        snprintf(key, sizeof key, "command.%s", name);
        const char *winner = config_get(r->cfg, "conflicts", key);
        if (winner) {
            if (strcmp(nw->name, winner) == 0)
                return true;
            if (strcmp(cur->name, winner) == 0)
                return false;
        }
    }
    return nw->priority > cur->priority;
}

int reg_command_add(struct registry *r, const struct owner *o, const char *name, axon_command_fn fn,
                    void *ud) {
    if (!r || !o || !name || !fn)
        return AXON_ERR;
    struct command *c = cmd_find(r, name);
    if (c) {
        if (!cmd_new_wins(r, name, c->owner, o)) {
            diag_add("%s command %s lost to %s", o->name, name, c->owner->name);
            return AXON_ERR_CONFLICT;
        }
        diag_add("%s command %s lost to %s", c->owner->name, name, o->name);
        c->owner = o;
        c->fn = fn;
        c->ud = ud;
        return AXON_OK;
    }
    if (!grow((void **)&r->cmds, &r->capcmds, r->ncmds, sizeof *r->cmds))
        return AXON_ERR;
    char *copy = dup_str(name);
    if (!copy)
        return AXON_ERR;
    r->cmds[r->ncmds++] = (struct command){copy, o, fn, ud};
    return AXON_OK;
}

int reg_command_run(struct registry *r, const char *name, const char *args) {
    if (!r || !name)
        return AXON_ERR_NOT_FOUND;
    struct command *c = cmd_find(r, name);
    if (!c)
        return AXON_ERR_NOT_FOUND;
    /* copy: the callback may register commands and move the array */
    struct command cmd = *c;
    return cmd.fn(cmd.owner->host, args, cmd.ud);
}

/* ---- events ---- */

static struct event *ev_find(struct registry *r, const char *name, bool create) {
    for (size_t i = 0; i < r->nevs; i++)
        if (strcmp(r->evs[i]->name, name) == 0)
            return r->evs[i];
    if (!create || !grow((void **)&r->evs, &r->capevs, r->nevs, sizeof *r->evs))
        return NULL;
    struct event *e = calloc(1, sizeof *e);
    if (!e)
        return NULL;
    e->name = dup_str(name);
    if (!e->name) {
        free(e);
        return NULL;
    }
    r->evs[r->nevs++] = e;
    return e;
}

int reg_subscribe(struct registry *r, const struct owner *o, const char *event, axon_event_fn fn,
                  void *ud) {
    if (!r || !o || !event || !fn)
        return AXON_ERR;
    struct event *e = ev_find(r, event, true);
    if (!e || !grow((void **)&e->subs, &e->cap, e->n, sizeof *e->subs))
        return AXON_ERR;
    size_t pos = e->n;
    while (pos > 0 && e->subs[pos - 1].owner->priority < o->priority)
        pos--;
    memmove(&e->subs[pos + 1], &e->subs[pos], (e->n - pos) * sizeof *e->subs);
    e->subs[pos] = (struct sub){o, fn, ud};
    e->n++;
    return AXON_OK;
}

int reg_emit(struct registry *r, const char *event, const void *payload) {
    if (!r || !event)
        return AXON_CONTINUE;
    struct event *e = ev_find(r, event, false);
    if (!e || e->n == 0)
        return AXON_CONTINUE;
    /* snapshot: handlers added during the emit only run from the next one */
    size_t n = e->n;
    struct sub *snap = malloc(n * sizeof *snap);
    if (!snap)
        return AXON_CONTINUE;
    memcpy(snap, e->subs, n * sizeof *snap);
    int result = AXON_CONTINUE;
    for (size_t i = 0; i < n; i++) {
        if (snap[i].fn(snap[i].owner->host, event, payload, snap[i].ud) == AXON_CONSUMED) {
            result = AXON_CONSUMED;
            break;
        }
    }
    free(snap);
    return result;
}

/* ---- rollback ---- */

void reg_remove_owner(struct registry *r, const struct owner *o) {
    if (!r || !o)
        return;
    for (size_t i = 0; i < r->nsvcs; i++) {
        struct service *s = r->svcs[i];
        if (s->has_base && s->layers[0].owner == o) {
            if (s->replaced && s->has_prev) {
                s->layers[0] = s->prev_base;
                s->minor = s->prev_minor;
            } else {
                /* Without a base the chain must be empty. Wrappers of other owners
                 * cannot exist here: they load after their base provider. */
                for (size_t k = 0; k < s->nlayers; k++)
                    free(s->layers[k].next);
                s->nlayers = 0;
                s->has_base = false;
                s->head->vtable = NULL;
                s->head->self = NULL;
            }
            s->replaced = s->has_prev = false;
        }
        size_t j = 0;
        for (size_t k = 0; k < s->nlayers; k++) {
            if (k > 0 && s->layers[k].owner == o)
                free(s->layers[k].next);
            else
                s->layers[j++] = s->layers[k];
        }
        s->nlayers = j;
        svc_relink(s);
    }
    size_t j = 0;
    for (size_t i = 0; i < r->ncmds; i++) {
        if (r->cmds[i].owner == o)
            free(r->cmds[i].name);
        else
            r->cmds[j++] = r->cmds[i];
    }
    r->ncmds = j;
    for (size_t i = 0; i < r->nevs; i++) {
        struct event *e = r->evs[i];
        size_t k = 0;
        for (size_t m = 0; m < e->n; m++)
            if (e->subs[m].owner != o)
                e->subs[k++] = e->subs[m];
        e->n = k;
    }
}
