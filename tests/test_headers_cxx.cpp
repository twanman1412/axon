#include <cstddef>
#include <cstdint>

#include "axon/axon.h"
#include "axon/buffer.h"
#include "axon/view.h"

static_assert(AXON_ABI_MAJOR == 0, "abi major");
static_assert(offsetof(axon_host, size) == 0, "host size first");
static_assert(offsetof(axon_buffer_v1, size) == 0, "buffer size first");
static_assert(offsetof(axon_view_v1, size) == 0, "view size first");
static_assert(offsetof(axon_plugin_desc, size) == 0, "plugin desc size first");
static_assert(offsetof(axon_region_spec, size) == 0, "region spec size first");

int main() { return 0; }
