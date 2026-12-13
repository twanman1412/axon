#include "axon/axon.h"
#include "mode/mode.h"

/* Insert mode. Until the buffer can be edited, plain characters are swallowed so
 * they never reach normal-mode bindings; Esc returns to normal. Keys with
 * modifiers and special keys fall through. */
static int on_key(const struct axon_host *h, const char *event, const void *payload, void *ud) {
    (void)event;
    (void)ud;
    const struct axon_key_event *k = payload;
    if (k->code == AXON_KEY_ESC && k->mods == 0) {
        h->run_command(h, "mode.set", "normal");
        return AXON_CONSUMED;
    }
    if (k->code == AXON_KEY_CHAR && (k->mods & ~AXON_MOD_SHIFT) == 0)
        return AXON_CONSUMED;
    return AXON_CONTINUE;
}

static int insert_init(const struct axon_host *h, void **ctx) {
    *ctx = NULL;
    return h->subscribe(h, AXON_MODE_KEY_EVENT("insert"), on_key, NULL);
}

static const struct axon_service_decl deps[] = {
    {AXON_MODE_SERVICE, AXON_MODE_MAJOR, AXON_MODE_MINOR}, {0}};

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "insert",
    .version = "0.1",
    .priority = 0,
    .deps = deps,
    .init = insert_init,
};
