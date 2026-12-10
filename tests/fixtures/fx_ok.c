#include "axon/axon.h"

static const struct axon_service_decl provides[] = {{"fx", 1, 0}, {0}};

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "fx_ok",
    .version = "0.1",
    .provides = provides,
};
