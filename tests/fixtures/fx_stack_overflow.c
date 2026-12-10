#include "axon/axon.h"

/* A volatile flag the compiler can't prove true keeps the recursion from being
 * flagged as infinite, and the volatile frame keeps it from becoming a loop. */
static volatile int keep_going = 1;

static int recurse(int depth) {
    volatile char frame[512];
    frame[0] = (char)depth;
    if (!keep_going)
        return frame[0];
    return recurse(depth + 1) + frame[0];
}

static int on_key(const struct axon_host *h, const char *event, const void *payload, void *ud) {
    (void)h;
    (void)event;
    (void)ud;
    const struct axon_key_event *k = payload;
    if (k->code == AXON_KEY_CHAR && k->codepoint == 'x' && k->mods == 0)
        return recurse(0);
    return AXON_CONTINUE;
}

static int overflow_init(const struct axon_host *host, void **ctx) {
    *ctx = NULL;
    return host->subscribe(host, AXON_EVENT_KEY, on_key, NULL);
}

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "fx_stack_overflow",
    .version = "0.1",
    .init = overflow_init,
};
