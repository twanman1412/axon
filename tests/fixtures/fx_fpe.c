#include "axon/axon.h"

/* Both operands volatile: the compiler can't see the zero, and can't rewrite
 * 1 / x as a comparison (which GCC does at -O2, so it never traps). */
static volatile int numerator = 7;
static volatile int zero;

static int on_key(const struct axon_host *h, const char *event, const void *payload, void *ud) {
    (void)h;
    (void)event;
    (void)ud;
    const struct axon_key_event *k = payload;
    if (k->code == AXON_KEY_CHAR && k->codepoint == 'x' && k->mods == 0)
        return numerator / zero;
    return AXON_CONTINUE;
}

static int fpe_init(const struct axon_host *host, void **ctx) {
    *ctx = NULL;
    return host->subscribe(host, AXON_EVENT_KEY, on_key, NULL);
}

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "fx_fpe",
    .version = "0.1",
    .init = fpe_init,
};
