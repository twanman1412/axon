#ifndef AXON_KERNEL_H
#define AXON_KERNEL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "axon/axon.h"
#include "axon/view.h"
#include "grid.h"
#include "keys.h"
#include "layout.h"
#include "loader.h"
#include "registry.h"

#define AXON_VERSION "0.1.0"

int kernel_main(int argc, char **argv);

/* ---- view service (view.c) ---- */

struct view;
/* Draws the outermost `buffer` of r. Size comes from the host's region_size at
 * draw time, or view_set_size before the first draw. */
struct view *view_new(struct registry *r);
void view_free(struct view *v);
void view_set_size(struct view *v, uint32_t rows, uint32_t cols);
const struct axon_view_v1 *view_vtable(void);

/* ---- kernel state shared by kernel.c and host.c ---- */

struct kernel;

/* One per plugin, plus one for the kernel itself. Lives until shutdown. */
struct plugin_rec {
    struct kernel *k;
    const struct candidate *cand;
    struct owner owner;
    struct axon_host host;
    char *section;               /* "plugin.<name>" */
    bool *done_provides, *done_replaces, *done_wraps; /* per declaration */
    bool view_owner;             /* replaced or wrapped `view` (or is the kernel) */
    bool dead;                   /* skipped: its registrations were removed */
    void *ctx;
};

struct region {
    struct layout_claim claim;
    struct plugin_rec *rec;
    axon_draw_fn fn;
    void *ud;
    struct layout_out out;
    bool dead;
};

/* fd watch / timer trampolines from host calls */
struct hook {
    struct hook *next;
    struct plugin_rec *rec;
    int fd;          /* fd hooks */
    int64_t timer;   /* timer hooks (0 for fd hooks) */
    bool repeat;
    axon_fd_fn fd_fn;
    axon_cb_fn cb_fn;
    void *ud;
};

struct kernel {
    struct config *cfg;
    struct registry *reg;
    struct loop *loop;
    struct buffer *buf;
    struct view *view;
    const char *log_path;

    struct region *regions;
    size_t nregions, capregions;
    uint64_t claim_seq;
    struct rect main_area;
    uint32_t rows, cols;
    bool layout_dirty;

    struct grid front, back;
    bool full_redraw;
    bool redraw;
    bool cursor_set;
    uint32_t cursor_row, cursor_col; /* absolute, 0-based */

    struct keydec kd;
    int64_t esc_timer;
    bool key_seen;
    bool diag_consumed;
    bool quitting;

    struct hook *hooks;
};

/* host.c */
void host_init(struct plugin_rec *rec, struct kernel *k);
/* Drops a skipped plugin's regions, fd watches and timers. */
void host_drop(struct plugin_rec *rec);
void host_free_hooks(struct kernel *k);
/* Recompute region rects from the current terminal size. */
void kernel_layout(struct kernel *k);

#endif
