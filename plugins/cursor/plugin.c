#include "axon/axon.h"
#include "axon/buffer.h"
#include "axon/view.h"
#include "cursor.h"
#include "cursor_logic.h"

static struct {
    const struct axon_service_ref *buffer, *view;
    struct cursor_state st;
} C;

#define BUF ((const struct axon_buffer_v1 *)C.buffer->vtable)
#define VIEW ((const struct axon_view_v1 *)C.view->vtable)

/* Scroll the view to the cursor, place the terminal cursor, redraw, announce. */
static void apply(const struct axon_host *h) {
    VIEW->set_top_line(C.view->self, cursor_scroll(VIEW->top_line(C.view->self),
                                                   VIEW->height(C.view->self), C.st.pos.line));
    VIEW->set_cursor(C.view->self, C.st.pos);
    h->request_redraw(h);
    h->emit(h, AXON_CURSOR_EVENT_MOVED, &C.st.pos);
}

/* The service vtable has no host parameter, so keep the one given to init. */
static const struct axon_host *host;

static axon_pos svc_get(void *self) {
    (void)self;
    return C.st.pos;
}
static void svc_set(void *self, axon_pos p) {
    (void)self;
    cursor_set(&C.st, BUF, C.buffer->self, BUF->current(C.buffer->self), p);
    apply(host);
}
static void svc_move(void *self, int64_t dl, int64_t dc) {
    (void)self;
    cursor_move(&C.st, BUF, C.buffer->self, BUF->current(C.buffer->self), dl, dc);
    apply(host);
}

static void svc_set_past_end(void *self, bool allow) {
    C.st.past_end = allow;
    size_t want = C.st.want;
    svc_set(self, C.st.pos);
    C.st.want = want;
}

static const struct axon_cursor_v1 cursor_vt = {
    .size = sizeof(struct axon_cursor_v1),
    .get = svc_get,
    .set = svc_set,
    .move = svc_move,
    .set_past_end = svc_set_past_end,
};

static int cmd_move(const struct axon_host *h, void *ud, int64_t dl, int64_t dc) {
    (void)h;
    (void)ud;
    svc_move(NULL, dl, dc);
    return AXON_OK;
}
static int cmd_up(const struct axon_host *h, const char *a, void *ud) { (void)a; return cmd_move(h, ud, -1, 0); }
static int cmd_down(const struct axon_host *h, const char *a, void *ud) { (void)a; return cmd_move(h, ud, 1, 0); }
static int cmd_left(const struct axon_host *h, const char *a, void *ud) { (void)a; return cmd_move(h, ud, 0, -1); }
static int cmd_right(const struct axon_host *h, const char *a, void *ud) { (void)a; return cmd_move(h, ud, 0, 1); }

static int on_reapply(const struct axon_host *h, const char *event, const void *payload, void *ud) {
    (void)event;
    (void)payload;
    (void)ud;
    apply(h);
    return AXON_CONTINUE;
}

/* Keep the cursor on the same text after an edit (anyone's). */
static int on_changed(const struct axon_host *h, const char *event, const void *payload, void *ud) {
    (void)h;
    (void)event;
    (void)ud;
    const struct axon_buffer_change *c = payload;
    if (c->id == BUF->current(C.buffer->self))
        svc_set(NULL, cursor_shift(C.st.pos, c));
    return AXON_CONTINUE;
}

static int cursor_init(const struct axon_host *h, void **ctx) {
    *ctx = NULL;
    host = h;
    C.st = (struct cursor_state){0};
    C.buffer = h->get(h, AXON_BUFFER_SERVICE, AXON_BUFFER_MAJOR, AXON_BUFFER_MINOR);
    C.view = h->get(h, AXON_VIEW_SERVICE, AXON_VIEW_MAJOR, AXON_VIEW_MINOR);
    if (!C.buffer || !C.view) return AXON_ERR;
    int r = h->provide(h, AXON_CURSOR_SERVICE, AXON_CURSOR_MAJOR, AXON_CURSOR_MINOR, &cursor_vt, NULL);
    if (r != AXON_OK) return r;
    if (h->register_command(h, "cursor.up", cmd_up, NULL) != AXON_OK ||
        h->register_command(h, "cursor.down", cmd_down, NULL) != AXON_OK ||
        h->register_command(h, "cursor.left", cmd_left, NULL) != AXON_OK ||
        h->register_command(h, "cursor.right", cmd_right, NULL) != AXON_OK)
        return AXON_ERR;
    if (h->subscribe(h, AXON_EVENT_STARTUP, on_reapply, NULL) != AXON_OK ||
        h->subscribe(h, AXON_EVENT_RESIZE, on_reapply, NULL) != AXON_OK ||
        h->subscribe(h, AXON_BUFFER_EVENT_CHANGED, on_changed, NULL) != AXON_OK)
        return AXON_ERR;
    return AXON_OK;
}

static const struct axon_service_decl deps[] = {
    {AXON_BUFFER_SERVICE, AXON_BUFFER_MAJOR, AXON_BUFFER_MINOR},
    {AXON_VIEW_SERVICE, AXON_VIEW_MAJOR, AXON_VIEW_MINOR},
    {0}};
static const struct axon_service_decl provides[] = {
    {AXON_CURSOR_SERVICE, AXON_CURSOR_MAJOR, AXON_CURSOR_MINOR}, {0}};

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "cursor",
    .version = "0.1",
    .priority = 0,
    .deps = deps,
    .provides = provides,
    .init = cursor_init,
};
