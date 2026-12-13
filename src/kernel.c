#define _GNU_SOURCE
#include "kernel.h"

#include "axon/buffer.h"
#include "buffer.h"
#include "config.h"
#include "diag.h"
#include "loop.h"
#include "tty.h"

#include <errno.h>
#include <locale.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define USAGE "usage: axon [--plugin-dir DIR] [--version] [FILE]\n"
#define KEY_BATCH 256

static const struct axon_service_decl kernel_provides[] = {
    {AXON_BUFFER_SERVICE, AXON_BUFFER_MAJOR, AXON_BUFFER_MINOR},
    {AXON_VIEW_SERVICE, AXON_VIEW_MAJOR, AXON_VIEW_MINOR},
    {0},
};

static const struct axon_plugin_desc kernel_desc = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "axon",
    .version = AXON_VERSION,
    .priority = INT32_MIN,
    .provides = kernel_provides,
};

/* ---- output ---- */

static void write_all(const char *s, size_t n) {
    while (n > 0) {
        ssize_t w = write(STDOUT_FILENO, s, n);
        if (w < 0) {
            if (errno == EINTR)
                continue;
            return;
        }
        s += (size_t)w;
        n -= (size_t)w;
    }
}

/* ---- layout and frames ---- */

void kernel_layout(struct kernel *k) {
    uint32_t rows, cols;
    tty_size(&rows, &cols);
    if (rows != k->rows || cols != k->cols) {
        k->rows = rows;
        k->cols = cols;
        grid_resize(&k->front, rows, cols);
        grid_resize(&k->back, rows, cols);
        k->full_redraw = true;
    }
    size_t n = 0;
    struct layout_claim *claims = malloc((k->nregions ? k->nregions : 1) * sizeof *claims);
    struct layout_out *outs = malloc((k->nregions ? k->nregions : 1) * sizeof *outs);
    if (!claims || !outs) {
        free(claims);
        free(outs);
        return;
    }
    for (size_t i = 0; i < k->nregions; i++)
        if (!k->regions[i].dead)
            claims[n++] = k->regions[i].claim;
    layout_compute(rows, cols, claims, n, k->cfg, outs, &k->main_area);
    for (size_t i = 0, j = 0; i < k->nregions; i++) {
        if (k->regions[i].dead)
            k->regions[i].out = (struct layout_out){{0, 0, 0, 0}, false};
        else
            k->regions[i].out = outs[j++];
    }
    free(claims);
    free(outs);
    view_set_size(k->view, k->main_area.rows, k->main_area.cols);
    k->layout_dirty = false;
}

static void draw_regions(struct kernel *k, uint32_t kind) {
    for (size_t i = 0; i < k->nregions; i++) {
        struct region *r = &k->regions[i];
        if (r->dead || r->claim.spec.kind != kind || !r->fn || r->out.rect.rows == 0 ||
            r->out.rect.cols == 0)
            continue;
        /* copy: the callback may claim regions and move the array */
        axon_draw_fn fn = r->fn;
        void *ud = r->ud;
        struct plugin_rec *rec = r->rec;
        fn(&rec->host, r->claim.id, ud);
    }
}

static bool banner_visible(struct kernel *k) {
    return diag_count() > 0 && !k->diag_consumed && !k->key_seen;
}

static void frame(void *ud) {
    struct kernel *k = ud;
    if (!k->redraw || k->quitting)
        return;
    k->redraw = false;
    if (k->layout_dirty)
        kernel_layout(k);
    grid_clear(&k->back);
    k->cursor_set = false;

    const struct axon_service_ref *view = reg_get(k->reg, AXON_VIEW_SERVICE, AXON_VIEW_MAJOR, 0);
    const struct owner *vo = reg_head_owner(k->reg, AXON_VIEW_SERVICE, AXON_VIEW_MAJOR);
    if (view && vo) {
        /* the outermost layer's owner draws through its own host */
        const struct axon_view_v1 *vt = view->vtable;
        vt->draw(view->self, vo->host, AXON_REGION_MAIN);
    }
    draw_regions(k, AXON_REGION_EDGE);
    draw_regions(k, AXON_REGION_ROW);

    if (banner_visible(k) && k->rows > 0) {
        char *text = diag_banner(k->log_path);
        if (text) {
            struct axon_style rev = {AXON_COLOR_DEFAULT, AXON_COLOR_DEFAULT, AXON_ATTR_REVERSE};
            struct rect row0 = {0, 0, 1, k->cols};
            grid_fill(&k->back, row0, 0, 0, 1, k->cols, ' ', rev);
            grid_text(&k->back, row0, 0, 0, text, strlen(text), rev);
            free(text);
        }
    }

    struct outbuf o = {0};
    grid_diff(k->full_redraw ? NULL : &k->front, &k->back, &o);
    k->full_redraw = false;
    if (k->cursor_set) {
        char seq[48];
        snprintf(seq, sizeof seq, "\x1b[%u;%uH\x1b[?25h", k->cursor_row + 1, k->cursor_col + 1);
        out_puts(&o, seq);
    } else {
        out_puts(&o, "\x1b[?25l");
    }
    write_all(o.data, o.len);
    out_free(&o);

    struct grid t = k->front;
    k->front = k->back;
    k->back = t;
}

/* ---- buffer ---- */

static void on_buffer_change(const struct axon_buffer_change *c, void *ud) {
    struct kernel *k = ud;
    k->redraw = true;
    reg_emit(k->reg, AXON_BUFFER_EVENT_CHANGED, c);
}

/* Saves through the outermost layer, so a wrapper sees it. */
static int save_cmd(const struct axon_host *h, const char *args, void *ud) {
    (void)args;
    (void)ud;
    const struct axon_service_ref *ref =
        h->get(h, AXON_BUFFER_SERVICE, AXON_BUFFER_MAJOR, AXON_BUFFER_MINOR);
    if (!ref)
        return AXON_ERR;
    const struct axon_buffer_v1 *vt = ref->vtable;
    axon_buffer_id id = vt->current(ref->self);
    if (vt->save(ref->self, id) != AXON_OK) {
        const char *path = vt->path(ref->self, id);
        h->log(h, AXON_LOG_ERROR, "cannot save %s: %s", path ? path : "[No Name]",
               path ? strerror(errno) : "no file name");
        return AXON_ERR;
    }
    return AXON_OK;
}

/* ---- input ---- */

static int quit_cmd(const struct axon_host *h, const char *args, void *ud) {
    (void)h;
    (void)args;
    struct kernel *k = ud;
    k->quitting = true;
    loop_stop(k->loop);
    return AXON_OK;
}

static void handle_keys(struct kernel *k, const struct axon_key_event *keys, size_t n) {
    for (size_t i = 0; i < n && !k->quitting; i++) {
        if (!k->key_seen) {
            if (banner_visible(k))
                k->redraw = true;
            k->key_seen = true;
        }
        int rc = reg_emit(k->reg, AXON_EVENT_KEY, &keys[i]);
        if (rc != AXON_CONSUMED && keys[i].code == AXON_KEY_CHAR && keys[i].codepoint == 'c' &&
            keys[i].mods == AXON_MOD_CTRL)
            reg_command_run(k->reg, "quit", NULL);
    }
}

static void stop(struct kernel *k) {
    k->quitting = true;
    loop_stop(k->loop);
}

static void esc_timeout(void *ud) {
    struct kernel *k = ud;
    struct axon_key_event keys[KEY_BATCH];
    k->esc_timer = 0;
    size_t n;
    while ((n = keydec_flush(&k->kd, keys, KEY_BATCH)) > 0)
        handle_keys(k, keys, n);
}

static void on_stdin(int fd, uint32_t revents, void *ud) {
    struct kernel *k = ud;
    unsigned char buf[4096];
    ssize_t got = read(fd, buf, sizeof buf);
    if (got < 0) {
        if (errno == EINTR || errno == EAGAIN)
            return;
        stop(k);
        return;
    }
    if (got == 0) {
        if (revents & (POLLHUP | POLLERR))
            stop(k);
        return;
    }
    struct axon_key_event keys[KEY_BATCH];
    size_t n = keydec_feed(&k->kd, buf, (size_t)got, keys, KEY_BATCH);
    handle_keys(k, keys, n);
    while (n > 0 && (n = keydec_feed(&k->kd, buf, 0, keys, KEY_BATCH)) > 0)
        handle_keys(k, keys, n);
    if (k->esc_timer > 0) {
        loop_cancel(k->loop, k->esc_timer);
        k->esc_timer = 0;
    }
    if (keydec_pending(&k->kd)) {
        int64_t id = loop_timer(k->loop, KEYDEC_ESC_TIMEOUT_MS, false, esc_timeout, k);
        k->esc_timer = id > 0 ? id : 0;
    }
}

static void on_winch(int fd, uint32_t revents, void *ud) {
    (void)revents;
    struct kernel *k = ud;
    char buf[64];
    while (read(fd, buf, sizeof buf) > 0) {
    }
    kernel_layout(k);
    struct axon_resize_event ev = {k->rows, k->cols};
    reg_emit(k->reg, AXON_EVENT_RESIZE, &ev);
    k->redraw = true;
}

/* ---- plugin init ---- */

static bool offers(const struct candidate *c, const struct axon_service_decl *want, bool minor) {
    const struct axon_service_decl *lists[] = {c->desc->provides, c->desc->replaces};
    for (size_t l = 0; l < 2; l++)
        for (const struct axon_service_decl *d = lists[l]; d && d->name; d++)
            if (d->major == want->major && strcmp(d->name, want->name) == 0 &&
                (!minor || d->minor >= want->minor))
                return true;
    return false;
}

/* The first dep / wrap base of c that no initialised candidate offers. */
static const struct axon_service_decl *first_unmet(const struct candidate *c, const bool *inited,
                                                   const struct candidate *all, size_t n) {
    const struct axon_service_decl *lists[] = {c->desc->deps, c->desc->wraps};
    for (size_t l = 0; l < 2; l++)
        for (const struct axon_service_decl *d = lists[l]; d && d->name; d++) {
            bool ok = false;
            for (size_t j = 0; j < n && !ok; j++)
                ok = inited[j] && &all[j] != c && offers(&all[j], d, l == 0);
            if (!ok)
                return d;
        }
    return NULL;
}

/* The first declared service rec did not register, or NULL. */
static const struct axon_service_decl *first_missing(const struct plugin_rec *rec) {
    const struct axon_plugin_desc *desc = rec->cand->desc;
    const struct axon_service_decl *lists[] = {desc->provides, desc->replaces, desc->wraps};
    const bool *done[] = {rec->done_provides, rec->done_replaces, rec->done_wraps};
    for (size_t l = 0; l < 3; l++) {
        size_t i = 0;
        for (const struct axon_service_decl *d = lists[l]; d && d->name; d++, i++)
            if (!done[l][i])
                return d;
    }
    return NULL;
}

/* ---- main ---- */

int kernel_main(int argc, char **argv) {
    setlocale(LC_CTYPE, "");

    const char *plugin_dir_arg = NULL, *file = NULL;
    bool opts_done = false;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (!opts_done && strcmp(a, "--") == 0) {
            opts_done = true;
        } else if (!opts_done && strcmp(a, "--version") == 0) {
            fputs("axon " AXON_VERSION "\n", stdout);
            return 0;
        } else if (!opts_done && strcmp(a, "--plugin-dir") == 0 && i + 1 < argc) {
            plugin_dir_arg = argv[++i];
        } else if ((!opts_done && a[0] == '-' && a[1] != '\0') || file) {
            fputs(USAGE, stderr);
            return 2;
        } else {
            file = a;
        }
    }

    struct kernel kern = {0};
    struct kernel *k = &kern;
    char *log_path = strdup(diag_default_log_path());
    k->log_path = log_path;
    diag_init(log_path);
    k->cfg = config_load(diag_default_config_path());
    k->buf = buffer_open(file);

    char *plugin_dir = strdup(plugin_dir_arg ? plugin_dir_arg : diag_default_plugin_dir());
    struct candidate *cands = NULL;
    size_t n = plugin_dir ? loader_discover(plugin_dir, k->cfg, &cands) : 0;
    struct candidate *all = realloc(cands, (n + 1) * sizeof *all);
    size_t *order = malloc((n + 1) * sizeof *order);
    bool *inited = calloc(n + 1, sizeof *inited);
    size_t *init_list = malloc((n + 1) * sizeof *init_list);
    struct plugin_rec *recs = calloc(n + 1, sizeof *recs);
    k->reg = registry_new(k->cfg);
    k->loop = loop_new();
    k->view = view_new(k->reg);
    if (!all || !order || !inited || !init_list || !recs || !k->cfg || !k->buf || !k->reg ||
        !k->loop || !k->view || !log_path || !plugin_dir) {
        fputs("axon: out of memory\n", stderr);
        return 1;
    }
    cands = all;
    cands[n] = (struct candidate){&kernel_desc, NULL, INT32_MIN, NULL};
    size_t norder = loader_resolve(cands, n + 1, k->cfg, order);

    for (size_t i = 0; i <= n; i++) {
        recs[i].cand = &cands[i];
        host_init(&recs[i], k);
    }
    struct plugin_rec *krec = &recs[n]; /* the kernel's own record */
    krec->view_owner = true;
    k->layout_dirty = true;
    kernel_layout(k);
    const struct axon_host *kh = &krec->host;
    kh->provide(kh, AXON_BUFFER_SERVICE, AXON_BUFFER_MAJOR, AXON_BUFFER_MINOR, buffer_vtable(),
                k->buf);
    kh->provide(kh, AXON_VIEW_SERVICE, AXON_VIEW_MAJOR, AXON_VIEW_MINOR, view_vtable(), k->view);
    kh->register_command(kh, "quit", quit_cmd, k);
    kh->register_command(kh, "buffer.save", save_cmd, k);
    buffer_on_change(k->buf, on_buffer_change, k);
    inited[n] = true;

    size_t ninit = 0;
    for (size_t oi = 0; oi < norder; oi++) {
        size_t i = order[oi];
        if (i == n)
            continue;
        struct plugin_rec *rec = &recs[i];
        const struct axon_plugin_desc *desc = cands[i].desc;
        if (!loader_deps_met(&cands[i], inited, cands, n + 1)) {
            const struct axon_service_decl *d = first_unmet(&cands[i], inited, cands, n + 1);
            diag_add("%s skipped: %s v%u missing", desc->name, d ? d->name : "?", d ? d->major : 0);
            rec->dead = true;
            continue;
        }
        if (desc->init && desc->init(&rec->host, &rec->ctx) != 0) {
            diag_add("%s skipped: init failed", desc->name);
            host_drop(rec);
            continue;
        }
        const struct axon_service_decl *miss = first_missing(rec);
        if (miss) {
            diag_add("%s skipped: did not provide %s v%u", desc->name, miss->name, miss->major);
            if (desc->deinit)
                desc->deinit(rec->ctx);
            host_drop(rec);
            continue;
        }
        inited[i] = true;
        init_list[ninit++] = i;
    }

    tty_install_handlers();
    int status = 0;
    bool started = false;
    if (tty_enter() != 0) {
        fputs("axon: stdin is not a terminal\n", stderr);
        status = 1;
    } else {
        started = true;
        loop_watch(k->loop, STDIN_FILENO, POLLIN, on_stdin, k);
        loop_watch(k->loop, tty_winch_fd(), POLLIN, on_winch, k);
        loop_set_idle(k->loop, frame, k);

        /* Lay out the regions claimed during init before `startup`, so view
         * sizes are right in startup handlers, and again (if startup claimed
         * more) before `diagnostics`, so absolute-row conflicts are in it. */
        kernel_layout(k);
        reg_emit(k->reg, AXON_EVENT_STARTUP, NULL);
        if (k->layout_dirty)
            kernel_layout(k);
        if (diag_count() > 0) {
            struct axon_diagnostics_event ev = {diag_count(), diag_all()};
            k->diag_consumed = reg_emit(k->reg, AXON_EVENT_DIAGNOSTICS, &ev) == AXON_CONSUMED;
        }
        k->layout_dirty = true;
        k->redraw = true;
        frame(k);
        if (!k->quitting)
            loop_run(k->loop);
    }

    /* shutdown */
    if (started)
        reg_emit(k->reg, AXON_EVENT_SHUTDOWN, NULL);
    for (size_t j = ninit; j-- > 0;) {
        const struct axon_plugin_desc *desc = cands[init_list[j]].desc;
        if (desc->deinit)
            desc->deinit(recs[init_list[j]].ctx);
    }
    host_free_hooks(k);
    registry_free(k->reg);
    loader_free(cands, n + 1);
    tty_leave();
    char *summary = diag_summary(log_path);
    if (summary) {
        fputs(summary, stdout);
        free(summary);
    }
    fflush(stdout);

    for (size_t i = 0; i <= n; i++) {
        free(recs[i].section);
        free(recs[i].done_provides);
        free(recs[i].done_replaces);
        free(recs[i].done_wraps);
    }
    free(recs);
    free(k->regions);
    free(order);
    free(inited);
    free(init_list);
    view_free(k->view);
    buffer_free(k->buf);
    config_free(k->cfg);
    loop_free(k->loop);
    grid_free(&k->front);
    grid_free(&k->back);
    keydec_free(&k->kd);
    layout_reset_diag();
    diag_init(NULL);
    diag_reset();
    free(plugin_dir);
    free(log_path);
    return status;
}
