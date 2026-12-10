#include "axon/axon.h"
#include "axon/buffer.h"
#include "axon/view.h"
#include "cursor/cursor.h"
#include "format.h"

#include <stdlib.h>
#include <string.h>

static uint32_t gutter_width = 4;
static bool relative = false;

static struct {
    const struct axon_service_ref *buffer, *view, *cursor;
} S;

#define BUF ((const struct axon_buffer_v1 *)S.buffer->vtable)
#define VIEW ((const struct axon_view_v1 *)S.view->vtable)
#define CUR ((const struct axon_cursor_v1 *)S.cursor->vtable)

/* The grid has no notion of newlines or escape codes: each row is drawn on its
 * own, and colour comes from axon_style. */
static void draw(const struct axon_host *h, axon_region region, void *ud) {
    (void)ud;
    uint32_t rows, cols;
    h->region_size(h, region, &rows, &cols);
    struct axon_style plain = {AXON_COLOR_DEFAULT, AXON_COLOR_DEFAULT, 0};
    struct axon_style current = {0x0000AA00, AXON_COLOR_DEFAULT, AXON_ATTR_BOLD};
    h->fill(h, region, 0, 0, rows, cols, ' ', plain);

    size_t top = VIEW->top_line(S.view->self);
    size_t count = BUF->line_count(S.buffer->self, BUF->current(S.buffer->self));
    size_t cursor_line = CUR->get(S.cursor->self).line;
    char text[64];
    for (uint32_t r = 0; r < rows && top + r < count; r++) {
        size_t line = top + r;
        size_t n = linenumbers_format(text, sizeof text, line, cursor_line, cols, relative);
        h->draw_text(h, region, r, 0, text, n, line == cursor_line ? current : plain);
    }
}

static int on_redraw(const struct axon_host *h, const char *event, const void *payload, void *ud) {
    (void)event;
    (void)payload;
    (void)ud;
    h->request_redraw(h);
    return AXON_CONTINUE;
}

static int linenumbers_init(const struct axon_host *h, void **ctx) {
    *ctx = NULL;
    S.buffer = h->get(h, AXON_BUFFER_SERVICE, AXON_BUFFER_MAJOR, AXON_BUFFER_MINOR);
    S.view = h->get(h, AXON_VIEW_SERVICE, AXON_VIEW_MAJOR, AXON_VIEW_MINOR);
    S.cursor = h->get(h, AXON_CURSOR_SERVICE, AXON_CURSOR_MAJOR, AXON_CURSOR_MINOR);

    const char *gw = h->config_get(h, "gutter_width");
    if (gw) {
        char *end;
        long v = strtol(gw, &end, 10);
        if (*gw == '\0' || *end != '\0' || v < 2 || v > 32) {
            h->log(h, AXON_LOG_ERROR, "gutter_width = %s must be a number from 2 to 32", gw);
            return AXON_ERR;
        }
        gutter_width = (uint32_t)v;
    }

    const char *rel = h->config_get(h, "relative");
    if (rel) {
        if (strcmp(rel, "true") == 0 || strcmp(rel, "1") == 0) {
            relative = true;
        } else if (strcmp(rel, "false") == 0 || strcmp(rel, "0") == 0) {
            relative = false;
        } else {
            h->log(h, AXON_LOG_ERROR, "relative = %s is not a valid boolean", rel);
            return AXON_ERR;
        }
    }

    if (!S.buffer || !S.view || !S.cursor)
        return AXON_ERR;
    struct axon_region_spec spec = {
        .size = sizeof(struct axon_region_spec),
        .kind = AXON_REGION_EDGE,
        .edge = AXON_EDGE_LEFT,
        .thickness = gutter_width,
    };
    if (h->claim_region(h, &spec, draw, NULL) < 0)
        return AXON_ERR;
    if (h->subscribe(h, AXON_CURSOR_EVENT_MOVED, on_redraw, NULL) != AXON_OK ||
        h->subscribe(h, AXON_EVENT_RESIZE, on_redraw, NULL) != AXON_OK)
        return AXON_ERR;
    return AXON_OK;
}

static const struct axon_service_decl deps[] = {
    {AXON_CURSOR_SERVICE, AXON_CURSOR_MAJOR, AXON_CURSOR_MINOR},
    {AXON_BUFFER_SERVICE, AXON_BUFFER_MAJOR, AXON_BUFFER_MINOR},
    {AXON_VIEW_SERVICE, AXON_VIEW_MAJOR, AXON_VIEW_MINOR},
    {0}};

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "linenumbers",
    .version = "0.1",
    /* Edge strips are laid out from the outside in, highest priority first.
     * Below the statusline's 0, so the gutter only spans the text area. */
    .priority = -10,
    .deps = deps,
    .init = linenumbers_init,
};
