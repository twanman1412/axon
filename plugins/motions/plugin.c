#include "axon/axon.h"
#include "cursor/cursor.h"
#include "mode/mode.h"

static int on_key(const struct axon_host *h, const char *event, const void *payload, void *ud) {
    (void)event;
    (void)ud;
    const struct axon_key_event *k = payload;
    if (k->code == AXON_KEY_CHAR && k->codepoint == 's' && k->mods == AXON_MOD_CTRL) {
        h->run_command(h, "buffer.save", NULL);
        return AXON_CONSUMED;
    }
    if (k->code != AXON_KEY_CHAR || k->mods != 0)
        return AXON_CONTINUE;
    const char *cmd = NULL;
    switch (k->codepoint) {
    case 'h': cmd = "cursor.left"; break;
    case 'j': cmd = "cursor.down"; break;
    case 'k': cmd = "cursor.up"; break;
    case 'l': cmd = "cursor.right"; break;
    case 'q': cmd = "quit"; break;
    case 'i':
        h->run_command(h, "mode.set", "insert");
        return AXON_CONSUMED;
    default: return AXON_CONTINUE;
    }
    h->run_command(h, cmd, NULL);
    return AXON_CONSUMED;
}

static int motions_init(const struct axon_host *h, void **ctx) {
    *ctx = NULL;
    return h->subscribe(h, AXON_MODE_KEY_EVENT("normal"), on_key, NULL);
}

static const struct axon_service_decl deps[] = {
    {AXON_CURSOR_SERVICE, AXON_CURSOR_MAJOR, AXON_CURSOR_MINOR},
    {AXON_MODE_SERVICE, AXON_MODE_MAJOR, AXON_MODE_MINOR},
    {0}};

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
