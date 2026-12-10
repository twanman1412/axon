#include "axon/axon.h"
#include "cursor/cursor.h"

static int on_key(const struct axon_host *h, const char *event, const void *payload, void *ud) {
    (void)event;
    (void)ud;
    const struct axon_key_event *k = payload;
    if (k->code != AXON_KEY_CHAR || k->mods != 0)
        return AXON_CONTINUE;
    const char *cmd = NULL;
    switch (k->codepoint) {
    case 'h': cmd = "cursor.left"; break;
    case 'j': cmd = "cursor.down"; break;
    case 'k': cmd = "cursor.up"; break;
    case 'l': cmd = "cursor.right"; break;
    case 'q': cmd = "quit"; break;
    default: return AXON_CONTINUE;
    }
    h->run_command(h, cmd, NULL);
    return AXON_CONSUMED;
}

static int motions_init(const struct axon_host *h, void **ctx) {
    *ctx = NULL;
    return h->subscribe(h, AXON_EVENT_KEY, on_key, NULL);
}

static const struct axon_service_decl deps[] = {
    {AXON_CURSOR_SERVICE, AXON_CURSOR_MAJOR, AXON_CURSOR_MINOR}, {0}};

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "motions",
    .version = "0.1",
    .priority = 0,
    .deps = deps,
    .init = motions_init,
};
