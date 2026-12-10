#define _GNU_SOURCE
#include "kernel.h"

#include "config.h"
#include "diag.h"
#include "loop.h"
#include "tty.h"

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static struct plugin_rec *rec_of(const struct axon_host *h) {
    return h->plugin;
}

/* Index of (name, major) in a declaration list, or -1. */
static int declared(const struct axon_service_decl *list, const char *name, uint32_t major) {
    int i = 0;
    for (const struct axon_service_decl *d = list; d && d->name; d++, i++)
        if (d->major == major && strcmp(d->name, name) == 0)
            return i;
    return -1;
}

static bool is_view(const char *name, uint32_t major) {
    return major == AXON_VIEW_MAJOR && strcmp(name, AXON_VIEW_SERVICE) == 0;
}

/* ---- services ---- */

static int h_provide(const struct axon_host *h, const char *name, uint32_t major, uint32_t minor,
                     const void *vtable, void *self) {
    struct plugin_rec *rec = rec_of(h);
    int i = name ? declared(rec->cand->desc->provides, name, major) : -1;
    if (i < 0)
        return AXON_ERR_UNDECLARED;
    int rc = reg_provide(rec->k->reg, &rec->owner, name, major, minor, vtable, self);
    if (rc == AXON_OK) {
        rec->done_provides[i] = true;
        if (is_view(name, major))
            rec->view_owner = true;
    }
    return rc;
}

static int h_replace(const struct axon_host *h, const char *name, uint32_t major, uint32_t minor,
                     const void *vtable, void *self) {
    struct plugin_rec *rec = rec_of(h);
    int i = name ? declared(rec->cand->desc->replaces, name, major) : -1;
    if (i < 0)
        return AXON_ERR_UNDECLARED;
    int rc = reg_replace(rec->k->reg, &rec->owner, name, major, minor, vtable, self);
    if (rc == AXON_OK) {
        rec->done_replaces[i] = true;
        if (is_view(name, major))
            rec->view_owner = true;
    }
    return rc;
}

static const struct axon_service_ref *h_wrap(const struct axon_host *h, const char *name,
                                             uint32_t major, const void *vtable, void *self) {
    struct plugin_rec *rec = rec_of(h);
    int i = name ? declared(rec->cand->desc->wraps, name, major) : -1;
    if (i < 0)
        return NULL;
    const struct axon_service_ref *next =
        reg_wrap(rec->k->reg, &rec->owner, name, major, vtable, self);
    if (next) {
        rec->done_wraps[i] = true;
        if (is_view(name, major))
            rec->view_owner = true;
    }
    return next;
}

static const struct axon_service_ref *h_get(const struct axon_host *h, const char *name,
                                            uint32_t major, uint32_t min_minor) {
    return reg_get(rec_of(h)->k->reg, name, major, min_minor);
}

/* ---- commands and events ---- */

static int h_register_command(const struct axon_host *h, const char *name, axon_command_fn fn,
                              void *ud) {
    struct plugin_rec *rec = rec_of(h);
    return reg_command_add(rec->k->reg, &rec->owner, name, fn, ud);
}

static int h_run_command(const struct axon_host *h, const char *name, const char *args) {
    return reg_command_run(rec_of(h)->k->reg, name, args);
}

static int h_subscribe(const struct axon_host *h, const char *event, axon_event_fn fn, void *ud) {
    struct plugin_rec *rec = rec_of(h);
    return reg_subscribe(rec->k->reg, &rec->owner, event, fn, ud);
}

static int h_emit(const struct axon_host *h, const char *event, const void *payload) {
    return reg_emit(rec_of(h)->k->reg, event, payload);
}

/* ---- regions and drawing ---- */

static axon_region h_claim_region(const struct axon_host *h, const struct axon_region_spec *spec,
                                  axon_draw_fn fn, void *ud) {
    struct plugin_rec *rec = rec_of(h);
    struct kernel *k = rec->k;
    /* the smallest spec this kernel understands: through `row` (ABI 0.1) */
    const size_t min_size =
        offsetof(struct axon_region_spec, row) + sizeof(((struct axon_region_spec *)0)->row);
    if (!spec || spec->size < min_size)
        return -1;
    if (spec->kind == AXON_REGION_EDGE) {
        if (spec->edge > AXON_EDGE_RIGHT)
            return -1;
    } else if (spec->kind != AXON_REGION_ROW) {
        return -1;
    }
    if (k->nregions == k->capregions) {
        size_t cap = k->capregions ? k->capregions * 2 : 8;
        struct region *p = realloc(k->regions, cap * sizeof *p);
        if (!p)
            return -1;
        k->regions = p;
        k->capregions = cap;
    }
    axon_region id = (axon_region)(k->nregions + 1);
    k->regions[k->nregions++] = (struct region){
        .claim = {id, rec->owner.name, rec->owner.priority, k->claim_seq++, {0}},
        .rec = rec,
        .fn = fn,
        .ud = ud,
    };
    /* copy what both sides know; a larger (newer) spec is truncated, members a
     * smaller (older) one lacks stay zero */
    struct axon_region_spec *dst = &k->regions[k->nregions - 1].claim.spec;
    memcpy(dst, spec, spec->size < sizeof *dst ? spec->size : sizeof *dst);
    dst->size = sizeof *dst;
    k->layout_dirty = true;
    k->redraw = true;
    return id;
}

static struct region *region_get(struct kernel *k, axon_region r) {
    if (r < 1 || (size_t)r > k->nregions || k->regions[r - 1].dead)
        return NULL;
    return &k->regions[r - 1];
}

/* The region's screen rect; false when it doesn't exist. */
static bool region_rect(struct kernel *k, axon_region r, struct rect *out) {
    if (k->layout_dirty)
        kernel_layout(k);
    if (r == AXON_REGION_MAIN) {
        *out = k->main_area;
        return true;
    }
    struct region *reg = region_get(k, r);
    if (!reg)
        return false;
    *out = reg->out.rect;
    return true;
}

/* May the caller draw into r? */
static bool may_draw(struct plugin_rec *rec, axon_region r, struct rect *rect) {
    if (r == AXON_REGION_MAIN) {
        if (!rec->view_owner)
            return false;
    } else {
        struct region *reg = region_get(rec->k, r);
        if (!reg || reg->rec != rec)
            return false;
    }
    return region_rect(rec->k, r, rect) && rect->rows > 0 && rect->cols > 0;
}

static void h_region_size(const struct axon_host *h, axon_region r, uint32_t *rows,
                          uint32_t *cols) {
    struct rect rect = {0, 0, 0, 0};
    if (!region_rect(rec_of(h)->k, r, &rect))
        rect = (struct rect){0, 0, 0, 0};
    if (rows)
        *rows = rect.rows;
    if (cols)
        *cols = rect.cols;
}

static void h_draw_text(const struct axon_host *h, axon_region r, uint32_t row, uint32_t col,
                        const char *utf8, size_t len, struct axon_style style) {
    struct plugin_rec *rec = rec_of(h);
    struct rect rect;
    if (!utf8 || !may_draw(rec, r, &rect))
        return;
    grid_text(&rec->k->back, rect, row, col, utf8, len, style);
}

static void h_fill(const struct axon_host *h, axon_region r, uint32_t row, uint32_t col,
                   uint32_t rows, uint32_t cols, uint32_t codepoint, struct axon_style style) {
    struct plugin_rec *rec = rec_of(h);
    struct rect rect;
    if (!may_draw(rec, r, &rect))
        return;
    grid_fill(&rec->k->back, rect, row, col, rows, cols, codepoint, style);
}

static void h_set_cursor(const struct axon_host *h, axon_region r, uint32_t row, uint32_t col) {
    struct plugin_rec *rec = rec_of(h);
    struct rect rect;
    if (!may_draw(rec, r, &rect) || row >= rect.rows || col >= rect.cols)
        return;
    rec->k->cursor_set = true;
    rec->k->cursor_row = rect.row + row;
    rec->k->cursor_col = rect.col + col;
}

static void h_request_redraw(const struct axon_host *h) {
    rec_of(h)->k->redraw = true;
}

/* ---- fds, timers, posts ---- */

static void hook_unlink(struct kernel *k, struct hook *hk) {
    for (struct hook **p = &k->hooks; *p; p = &(*p)->next)
        if (*p == hk) {
            *p = hk->next;
            return;
        }
}

static struct hook *hook_find_fd(struct kernel *k, int fd) {
    for (struct hook *hk = k->hooks; hk; hk = hk->next)
        if (hk->timer == 0 && hk->fd == fd)
            return hk;
    return NULL;
}

static void fd_tramp(int fd, uint32_t revents, void *ud) {
    struct hook *hk = ud;
    hk->fd_fn(&hk->rec->host, fd, revents, hk->ud);
}

static int h_watch_fd(const struct axon_host *h, int fd, uint32_t events, axon_fd_fn fn,
                      void *ud) {
    struct plugin_rec *rec = rec_of(h);
    struct kernel *k = rec->k;
    /* the kernel's own fds stay the kernel's */
    if (fd < 0 || !fn || fd == STDIN_FILENO || fd == tty_winch_fd())
        return AXON_ERR;
    struct hook *hk = hook_find_fd(k, fd);
    if (hk && hk->rec != rec)
        return AXON_ERR_CONFLICT; /* another plugin's watch stays theirs */
    bool fresh = !hk;
    if (fresh) {
        hk = calloc(1, sizeof *hk);
        if (!hk)
            return AXON_ERR;
    }
    hk->rec = rec;
    hk->fd = fd;
    hk->fd_fn = fn;
    hk->ud = ud;
    if (loop_watch(k->loop, fd, events, fd_tramp, hk) != 0) {
        if (fresh)
            free(hk);
        return AXON_ERR;
    }
    if (fresh) {
        hk->next = k->hooks;
        k->hooks = hk;
    }
    return AXON_OK;
}

static void h_unwatch_fd(const struct axon_host *h, int fd) {
    struct plugin_rec *rec = rec_of(h);
    struct hook *hk = hook_find_fd(rec->k, fd);
    if (!hk || hk->rec != rec)
        return;
    loop_unwatch(rec->k->loop, fd);
    hook_unlink(rec->k, hk);
    free(hk);
}

static void timer_tramp(void *ud) {
    struct hook *hk = ud;
    struct plugin_rec *rec = hk->rec;
    axon_cb_fn fn = hk->cb_fn;
    void *u = hk->ud;
    if (!hk->repeat) {
        hook_unlink(rec->k, hk);
        free(hk);
    }
    fn(&rec->host, u); /* may cancel (and free) a repeating hook */
}

static int64_t h_add_timer(const struct axon_host *h, uint32_t ms, bool repeat, axon_cb_fn fn,
                           void *ud) {
    struct plugin_rec *rec = rec_of(h);
    if (!fn)
        return -1;
    struct hook *hk = calloc(1, sizeof *hk);
    if (!hk)
        return -1;
    *hk = (struct hook){.rec = rec, .fd = -1, .repeat = repeat, .cb_fn = fn, .ud = ud};
    int64_t id = loop_timer(rec->k->loop, ms, repeat, timer_tramp, hk);
    if (id < 0) {
        free(hk);
        return -1;
    }
    hk->timer = id;
    hk->next = rec->k->hooks;
    rec->k->hooks = hk;
    return id;
}

static void h_cancel_timer(const struct axon_host *h, int64_t id) {
    struct plugin_rec *rec = rec_of(h);
    for (struct hook *hk = rec->k->hooks; hk; hk = hk->next)
        if (hk->timer == id && id > 0 && hk->rec == rec) {
            loop_cancel(rec->k->loop, id);
            hook_unlink(rec->k, hk);
            free(hk);
            return;
        }
}

struct posted {
    const struct axon_host *host;
    axon_cb_fn fn;
    void *ud;
};

static void post_tramp(void *ud) {
    struct posted p = *(struct posted *)ud;
    free(ud);
    if (!((struct plugin_rec *)p.host->plugin)->dead)
        p.fn(p.host, p.ud);
}

/* Thread-safe: touches only immutable record fields and the loop's queue. */
static int h_post(const struct axon_host *h, axon_cb_fn fn, void *ud) {
    if (!fn)
        return AXON_ERR;
    struct posted *p = malloc(sizeof *p);
    if (!p)
        return AXON_ERR;
    *p = (struct posted){h, fn, ud};
    if (loop_post(rec_of(h)->k->loop, post_tramp, p) != 0) {
        free(p);
        return AXON_ERR;
    }
    return AXON_OK;
}

/* ---- misc ---- */

static void h_log(const struct axon_host *h, int level, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    axlogv(level, rec_of(h)->owner.name, fmt, ap);
    va_end(ap);
}

static const char *h_config_get(const struct axon_host *h, const char *key) {
    struct plugin_rec *rec = rec_of(h);
    return key ? config_get(rec->k->cfg, rec->section, key) : NULL;
}

/* ---- lifecycle ---- */

static bool *decl_flags(const struct axon_service_decl *list) {
    size_t n = 0;
    for (const struct axon_service_decl *d = list; d && d->name; d++)
        n++;
    return calloc(n ? n : 1, sizeof(bool));
}

void host_init(struct plugin_rec *rec, struct kernel *k) {
    const struct axon_plugin_desc *desc = rec->cand->desc;
    rec->k = k;
    rec->owner = (struct owner){desc->name, rec->cand->priority, &rec->host};
    rec->host = (struct axon_host){
        .size = sizeof(struct axon_host),
        .abi_major = AXON_ABI_MAJOR,
        .abi_minor = AXON_ABI_MINOR,
        .plugin = rec,
        .provide = h_provide,
        .replace = h_replace,
        .wrap = h_wrap,
        .get = h_get,
        .register_command = h_register_command,
        .run_command = h_run_command,
        .subscribe = h_subscribe,
        .emit = h_emit,
        .claim_region = h_claim_region,
        .region_size = h_region_size,
        .draw_text = h_draw_text,
        .fill = h_fill,
        .set_cursor = h_set_cursor,
        .request_redraw = h_request_redraw,
        .watch_fd = h_watch_fd,
        .unwatch_fd = h_unwatch_fd,
        .add_timer = h_add_timer,
        .cancel_timer = h_cancel_timer,
        .post = h_post,
        .log = h_log,
        .config_get = h_config_get,
    };
    if (asprintf(&rec->section, "plugin.%s", desc->name) < 0)
        rec->section = NULL;
    rec->done_provides = decl_flags(desc->provides);
    rec->done_replaces = decl_flags(desc->replaces);
    rec->done_wraps = decl_flags(desc->wraps);
}

void host_drop(struct plugin_rec *rec) {
    struct kernel *k = rec->k;
    rec->dead = true;
    reg_remove_owner(k->reg, &rec->owner);
    for (size_t i = 0; i < k->nregions; i++)
        if (k->regions[i].rec == rec && !k->regions[i].dead) {
            k->regions[i].dead = true;
            k->layout_dirty = true;
        }
    for (struct hook **p = &k->hooks; *p;) {
        struct hook *hk = *p;
        if (hk->rec != rec) {
            p = &hk->next;
            continue;
        }
        if (hk->timer)
            loop_cancel(k->loop, hk->timer);
        else
            loop_unwatch(k->loop, hk->fd);
        *p = hk->next;
        free(hk);
    }
}

void host_free_hooks(struct kernel *k) {
    while (k->hooks) {
        struct hook *hk = k->hooks;
        k->hooks = hk->next;
        free(hk);
    }
}
