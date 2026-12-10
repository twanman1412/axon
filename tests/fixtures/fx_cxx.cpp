// A plugin written in C++: AXON_PLUGIN must give axon_plugin C linkage and
// external visibility even though a const object has internal linkage in C++.
#include "axon/axon.h"

static int cxx_init(const struct axon_host *host, void **ctx) {
    (void)host;
    *ctx = nullptr;
    return 0;
}

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "fx_cxx",
    .version = "0.1",
    .priority = 0,
    .deps = nullptr,
    .provides = nullptr,
    .replaces = nullptr,
    .wraps = nullptr,
    .init = cxx_init,
    .deinit = nullptr,
};
