#include "axon/axon.h"
#include "axon/buffer.h"
#include "cursor/cursor.h"
#include "format.h"
#include "mode/mode.h"

static struct {
    const struct axon_service_ref *buffer, *cursor, *mode;
} S;

#define BUF ((const struct axon_buffer_v1 *)S.buffer->vtable)
#define CUR ((const struct axon_cursor_v1 *)S.cursor->vtable)

static void draw(const struct axon_host *h, axon_region region, void *ud) {
    (void)ud;
    uint32_t rows, cols;
    h->region_size(h, region, &rows, &cols);
    struct axon_style st = {AXON_COLOR_DEFAULT, AXON_COLOR_DEFAULT, AXON_ATTR_REVERSE};
    h->fill(h, region, 0, 0, 1, cols, ' ', st);

    axon_pos p = CUR->get(S.cursor->self);
    axon_buffer_id id = BUF->current(S.buffer->self);
    struct axon_line l = BUF->line(S.buffer->self, id, p.line);
    size_t col = statusline_codepoint_col(l.utf8, l.len, p.col);
    /* mode is optional and not a dependency, so it may load after us: look it up
     * when drawing. The ref stays valid once found. */
    if (!S.mode)
        S.mode = h->get(h, AXON_MODE_SERVICE, AXON_MODE_MAJOR, AXON_MODE_MINOR);
    const char *mode =
        S.mode ? ((const struct axon_mode_v1 *)S.mode->vtable)->current(S.mode->self) : NULL;
    char text[512];
    size_t n =
        statusline_format(text, sizeof text, mode, BUF->path(S.buffer->self, id), p.line, col);
    h->draw_text(h, region, 0, 0, text, n, st);
}

static int on_redraw(const struct axon_host *h, const char *event, const void *payload, void *ud) {
    (void)event;
    (void)payload;
    (void)ud;
    h->request_redraw(h);
    return AXON_CONTINUE;
}

static int statusline_init(const struct axon_host *h, void **ctx) {
    *ctx = NULL;
    S.buffer = h->get(h, AXON_BUFFER_SERVICE, AXON_BUFFER_MAJOR, AXON_BUFFER_MINOR);
    S.cursor = h->get(h, AXON_CURSOR_SERVICE, AXON_CURSOR_MAJOR, AXON_CURSOR_MINOR);
    if (!S.buffer || !S.cursor)
        return AXON_ERR;
    struct axon_region_spec spec = {
        .size = sizeof(struct axon_region_spec),
        .kind = AXON_REGION_EDGE,
        .edge = AXON_EDGE_BOTTOM,
        .thickness = 1,
    };
    if (h->claim_region(h, &spec, draw, NULL) < 0)
        return AXON_ERR;
    if (h->subscribe(h, AXON_CURSOR_EVENT_MOVED, on_redraw, NULL) != AXON_OK ||
        h->subscribe(h, AXON_EVENT_RESIZE, on_redraw, NULL) != AXON_OK ||
        h->subscribe(h, AXON_MODE_EVENT_CHANGED, on_redraw, NULL) != AXON_OK)
        return AXON_ERR;
    return AXON_OK;
}

static const struct axon_service_decl deps[] = {
    {AXON_CURSOR_SERVICE, AXON_CURSOR_MAJOR, AXON_CURSOR_MINOR},
    {AXON_BUFFER_SERVICE, AXON_BUFFER_MAJOR, AXON_BUFFER_MINOR},
    {0}};

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "statusline",
    .version = "0.1",
    .priority = 0,
    .deps = deps,
    .init = statusline_init,
};
