#include "axon/axon.h"
#include "axon/view.h"

#include <stdio.h>
#include <string.h>

/* Records view.height() during `startup` and whether `diagnostics` reported its
 * own absolute-row conflict, then shows both in a bottom edge region. */
static uint32_t startup_height;
static int saw_row_conflict;

static int on_startup(const struct axon_host *h, const char *event, const void *payload, void *ud) {
    (void)event;
    (void)payload;
    (void)ud;
    const struct axon_service_ref *v = h->get(h, AXON_VIEW_SERVICE, AXON_VIEW_MAJOR, 0);
    if (v)
        startup_height = ((const struct axon_view_v1 *)v->vtable)->height(v->self);
    return AXON_CONTINUE;
}

static int on_diagnostics(const struct axon_host *h, const char *event, const void *payload,
                          void *ud) {
    (void)h;
    (void)event;
    (void)ud;
    const struct axon_diagnostics_event *ev = payload;
    for (size_t i = 0; i < ev->count; i++)
        if (strstr(ev->messages[i], "fx_startup row 0 lost to fx_startup"))
            saw_row_conflict = 1;
    return AXON_CONSUMED;
}

static void draw_status(const struct axon_host *h, axon_region r, void *ud) {
    (void)ud;
    char text[64];
    int n = snprintf(text, sizeof text, "STARTUP-H=%u DIAG-ROW=%d", startup_height,
                     saw_row_conflict);
    struct axon_style s = {AXON_COLOR_DEFAULT, AXON_COLOR_DEFAULT, 0};
    h->draw_text(h, r, 0, 0, text, (size_t)n, s);
}

static void draw_nothing(const struct axon_host *h, axon_region r, void *ud) {
    (void)h;
    (void)r;
    (void)ud;
}

static int startup_init(const struct axon_host *h, void **ctx) {
    *ctx = NULL;
    struct axon_region_spec bottom = {
        .size = sizeof(struct axon_region_spec),
        .kind = AXON_REGION_EDGE,
        .edge = AXON_EDGE_BOTTOM,
        .thickness = 1,
    };
    struct axon_region_spec row = {
        .size = sizeof(struct axon_region_spec),
        .kind = AXON_REGION_ROW,
        .row = 0,
    };
    if (h->claim_region(h, &bottom, draw_status, NULL) < 0 ||
        h->claim_region(h, &row, draw_nothing, NULL) < 0 ||
        h->claim_region(h, &row, draw_nothing, NULL) < 0) /* loses to the first */
        return AXON_ERR;
    if (h->subscribe(h, AXON_EVENT_STARTUP, on_startup, NULL) != AXON_OK ||
        h->subscribe(h, AXON_EVENT_DIAGNOSTICS, on_diagnostics, NULL) != AXON_OK)
        return AXON_ERR;
    return AXON_OK;
}

static const struct axon_service_decl deps[] = {{AXON_VIEW_SERVICE, AXON_VIEW_MAJOR, 0}, {0}};

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "fx_startup",
    .version = "0.1",
    .deps = deps,
    .init = startup_init,
};
