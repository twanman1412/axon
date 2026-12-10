#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#include "axon/axon.h"
#include "axon/buffer.h"
#include "axon/view.h"
#include "test.h"

TEST(abi_version) {
    CHECK_INT(AXON_ABI_MAJOR, 0);
    CHECK_INT(AXON_ABI_MINOR, 1);
}

TEST(size_first) {
    CHECK_INT(offsetof(struct axon_host, size), 0);
    CHECK_INT(offsetof(struct axon_buffer_v1, size), 0);
    CHECK_INT(offsetof(struct axon_view_v1, size), 0);
    CHECK_INT(offsetof(struct axon_plugin_desc, size), 0);
    CHECK_INT(offsetof(struct axon_region_spec, size), 0);
}

TEST(constants) {
    CHECK_STR(AXON_BUFFER_SERVICE, "buffer");
    CHECK_STR(AXON_VIEW_SERVICE, "view");
    CHECK_INT(AXON_BUFFER_MAJOR, 1);
    CHECK_INT(AXON_VIEW_MAJOR, 1);
    CHECK_STR(AXON_EVENT_KEY, "key");
}

int main(void) {
    RUN(abi_version);
    RUN(size_first);
    RUN(constants);
    return TEST_EXIT();
}
