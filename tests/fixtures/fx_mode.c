#include "axon/axon.h"
#include "mode/mode.h"

#include <stdio.h>
#include <string.h>

/* A two-mode handler for the mode plugin: in normal, `i` enters insert (via the
 * mode.set command); in insert, Esc returns to normal (via the service) and `q`
 * quits. Everything else falls through. Shows "MODE=<current>" on the bottom row,
 * refreshed on mode.changed. */
static const struct axon_service_ref *mode;
#define MODE ((const struct axon_mode_v1 *)mode->vtable)

static int on_normal(const struct axon_host *h, const char *event, const void *payload, void *ud) {
    (void)event;
    (void)ud;
    const struct axon_key_event *k = payload;
    if (k->code == AXON_KEY_CHAR && k->mods == 0 && k->codepoint == 'i') {
        h->run_command(h, "mode.set", " insert ");
        return AXON_CONSUMED;
    }
    return AXON_CONTINUE;
}

static int on_insert(const struct axon_host *h, const char *event, const void *payload, void *ud) {
    (void)event;
    (void)ud;
    const struct axon_key_event *k = payload;
    if (k->code == AXON_KEY_ESC) {
        MODE->set(mode->self, "normal");
        return AXON_CONSUMED;
    }
    if (k->code == AXON_KEY_CHAR && k->mods == 0 && k->codepoint == 'q') {
        h->run_command(h, "quit", NULL);
        return AXON_CONSUMED;
    }
    return AXON_CONTINUE;
}

static char shown[64] = "MODE=?";

static int on_changed(const struct axon_host *h, const char *event, const void *payload, void *ud) {
    (void)event;
    (void)ud;
    /* the payload and current() must agree */
    snprintf(shown, sizeof shown, "MODE=%s%s", (const char *)payload,
             strcmp(payload, MODE->current(mode->self)) == 0 ? "" : " MISMATCH");
    h->request_redraw(h);
    return AXON_CONTINUE;
}

static void draw(const struct axon_host *h, axon_region r, void *ud) {
    (void)ud;
    struct axon_style s = {AXON_COLOR_DEFAULT, AXON_COLOR_DEFAULT, 0};
    h->fill(h, r, 0, 0, 1, 40, ' ', s);
    h->draw_text(h, r, 0, 0, shown, strlen(shown), s);
}

static int fx_init(const struct axon_host *h, void **ctx) {
    *ctx = NULL;
    mode = h->get(h, AXON_MODE_SERVICE, AXON_MODE_MAJOR, AXON_MODE_MINOR);
    if (!mode)
        return AXON_ERR;
    snprintf(shown, sizeof shown, "MODE=%s", MODE->current(mode->self));
    /* invalid names are refused and leave the mode alone */
    if (MODE->set(mode->self, "bad.name") != AXON_ERR ||
        h->run_command(h, "mode.set", "") != AXON_ERR)
        return AXON_ERR;
    struct axon_region_spec bottom = {
        .size = sizeof(struct axon_region_spec),
        .kind = AXON_REGION_EDGE,
        .edge = AXON_EDGE_BOTTOM,
        .thickness = 1,
    };
    if (h->claim_region(h, &bottom, draw, NULL) < 0)
        return AXON_ERR;
    if (h->subscribe(h, AXON_MODE_KEY_EVENT("normal"), on_normal, NULL) != AXON_OK ||
        h->subscribe(h, AXON_MODE_KEY_EVENT("insert"), on_insert, NULL) != AXON_OK ||
        h->subscribe(h, AXON_MODE_EVENT_CHANGED, on_changed, NULL) != AXON_OK)
        return AXON_ERR;
    return AXON_OK;
}

static const struct axon_service_decl deps[] = {
    {AXON_MODE_SERVICE, AXON_MODE_MAJOR, AXON_MODE_MINOR}, {0}};

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "fx_mode",
    .version = "0.1",
    .deps = deps,
    .init = fx_init,
};
