#include "axon/axon.h"

static int greet(const struct axon_host *h, const char *args, void *ud) {
    (void)args;
    (void)ud;
    h->log(h, AXON_LOG_INFO, "hello from a plugin");
    return AXON_OK;
}

static int hello_init(const struct axon_host *h, void **ctx) {
    *ctx = NULL;
    return h->register_command(h, "hello.greet", greet, NULL);
}

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "hello",
    .version = "0.1",
    .init = hello_init,
};
