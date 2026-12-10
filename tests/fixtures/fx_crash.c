#include "axon/axon.h"

/* Read through a volatile pointer so the compiler can't see the NULL and
 * replace the store with a trap. */
static int *volatile null_ptr;

static int on_key(const struct axon_host *h, const char *event, const void *payload, void *ud) {
    (void)h;
    (void)event;
    (void)ud;
    const struct axon_key_event *k = payload;
    if (k->code == AXON_KEY_CHAR && k->codepoint == 'x' && k->mods == 0)
        *null_ptr = 1;
    return AXON_CONTINUE;
}

static int crash_init(const struct axon_host *host, void **ctx) {
    *ctx = NULL;
    return host->subscribe(host, AXON_EVENT_KEY, on_key, NULL);
}

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "fx_crash",
    .version = "0.1",
    .init = crash_init,
};
