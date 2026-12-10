#include "axon/axon.h"

/* A descriptor claiming to be smaller than any the kernel knows. */
AXON_PLUGIN = {
    .size = 4,
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "fx_size_bad",
    .version = "0.1",
};
