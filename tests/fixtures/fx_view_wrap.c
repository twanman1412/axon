#include "axon/view.h"

#include <string.h>

/* Wraps view: forwards everything to `next`, and after the inner draw writes
 * its config value `marker` on MAIN through the host draw() was given. */
static const struct axon_service_ref *next;

#define NEXT_VT ((const struct axon_view_v1 *)next->vtable)

static size_t w_top_line(void *self) {
    (void)self;
    return NEXT_VT->top_line(next->self);
}
static void w_set_top_line(void *self, size_t n) {
    (void)self;
    NEXT_VT->set_top_line(next->self, n);
}
static uint32_t w_height(void *self) {
    (void)self;
    return NEXT_VT->height(next->self);
}
static uint32_t w_width(void *self) {
    (void)self;
    return NEXT_VT->width(next->self);
}
static void w_set_cursor(void *self, axon_pos pos) {
    (void)self;
    NEXT_VT->set_cursor(next->self, pos);
}
static void w_draw(void *self, const struct axon_host *h, axon_region main) {
    (void)self;
    NEXT_VT->draw(next->self, h, main);
    const char *marker = h->config_get(h, "marker");
    if (marker) {
        struct axon_style s = {AXON_COLOR_DEFAULT, AXON_COLOR_DEFAULT, 0};
        h->draw_text(h, main, 0, 0, marker, strlen(marker), s);
    }
}

static const struct axon_view_v1 wrap_vt = {
    .size = sizeof(struct axon_view_v1),
    .top_line = w_top_line,
    .set_top_line = w_set_top_line,
    .height = w_height,
    .width = w_width,
    .set_cursor = w_set_cursor,
    .draw = w_draw,
};

static int wrap_init(const struct axon_host *host, void **ctx) {
    *ctx = NULL;
    next = host->wrap(host, AXON_VIEW_SERVICE, AXON_VIEW_MAJOR, &wrap_vt, NULL);
    return next ? 0 : -1;
}

static const struct axon_service_decl wraps[] = {{AXON_VIEW_SERVICE, AXON_VIEW_MAJOR, 0}, {0}};

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "fx_view_wrap",
    .version = "0.1",
    .wraps = wraps,
    .init = wrap_init,
};
