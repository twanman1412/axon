#include "axon/axon.h"

#include <string.h>

static void draw(const struct axon_host *h, axon_region region, void *ud) {
    (void)ud;
    static const char text[] = "hello from a region";
    struct axon_style bold = {AXON_COLOR_DEFAULT, AXON_COLOR_DEFAULT, AXON_ATTR_BOLD};
    h->draw_text(h, region, 0, 0, text, strlen(text), bold);
}

static int region_init(const struct axon_host *h, void **ctx) {
    *ctx = NULL;
    struct axon_region_spec spec = {
        .size = sizeof(struct axon_region_spec),
        .kind = AXON_REGION_EDGE,
        .edge = AXON_EDGE_TOP,
        .thickness = 1,
    };
    return h->claim_region(h, &spec, draw, NULL) < 0 ? AXON_ERR : AXON_OK;
}

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "region",
    .version = "0.1",
    .init = region_init,
};
