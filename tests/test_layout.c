#include "test.h"

#include "config.h"
#include "diag.h"
#include "layout.h"

static struct layout_claim edge(const char *owner, int32_t prio, uint64_t seq, uint32_t e, uint32_t size)
{
    return (struct layout_claim){(axon_region)seq + 1, owner, prio, seq,
                                 {.size = sizeof(struct axon_region_spec),
                                  .kind = AXON_REGION_EDGE,
                                  .edge = e,
                                  .thickness = size}};
}

static struct layout_claim row(const char *owner, int32_t prio, uint64_t seq, int32_t r)
{
    return (struct layout_claim){(axon_region)seq + 1, owner, prio, seq,
                                 {.size = sizeof(struct axon_region_spec),
                                  .kind = AXON_REGION_ROW,
                                  .row = r}};
}

#define RECT_IS(r, a, b, c, d) \
    do { CHECK_INT((r).row, a); CHECK_INT((r).col, b); CHECK_INT((r).rows, c); CHECK_INT((r).cols, d); } while (0)

static void reset(void) { diag_reset(); layout_reset_diag(); }

TEST(layout_bottom_stack)
{
    reset();
    struct layout_claim c[] = {edge("lo", 1, 0, AXON_EDGE_BOTTOM, 2), edge("hi", 5, 1, AXON_EDGE_BOTTOM, 2)};
    struct layout_out o[2];
    struct rect m;
    layout_compute(24, 80, c, 2, NULL, o, &m);
    RECT_IS(o[1].rect, 22, 0, 2, 80);
    RECT_IS(o[0].rect, 20, 0, 2, 80);
    RECT_IS(m, 0, 0, 20, 80);
}

TEST(layout_absolute_conflict_priority)
{
    reset();
    struct layout_claim c[] = {row("a", 1, 0, 0), row("b", 3, 1, 0)};
    struct layout_out o[2];
    struct rect m;
    layout_compute(24, 80, c, 2, NULL, o, &m);
    CHECK(o[0].lost);
    CHECK(!o[1].lost);
    RECT_IS(o[0].rect, 0, 0, 0, 0);
    RECT_IS(o[1].rect, 0, 0, 1, 80);
    CHECK_INT(diag_count(), 1);
    CHECK_STR(diag_get(0), "a row 0 lost to b");
    layout_compute(24, 80, c, 2, NULL, o, &m);
    CHECK_INT(diag_count(), 1);
    layout_reset_diag();
    layout_compute(24, 80, c, 2, NULL, o, &m);
    CHECK_INT(diag_count(), 2);
    reset();
}

TEST(layout_absolute_conflict_config)
{
    reset();
    struct config *cfg = config_parse("[conflicts]\nrow.0 = a\n");
    struct layout_claim c[] = {row("a", 1, 0, 0), row("b", 3, 1, 0)};
    struct layout_out o[2];
    struct rect m;
    layout_compute(24, 80, c, 2, cfg, o, &m);
    CHECK(!o[0].lost);
    CHECK(o[1].lost);
    CHECK_STR(diag_get(0), "b row 0 lost to a");
    config_free(cfg);
    reset();
}

TEST(layout_absolute_equal_first_wins)
{
    reset();
    struct layout_claim c[] = {row("a", 2, 7, 0), row("b", 2, 3, 0)};
    struct layout_out o[2];
    struct rect m;
    layout_compute(24, 80, c, 2, NULL, o, &m);
    CHECK(o[0].lost);
    CHECK(!o[1].lost);
    reset();
}

TEST(layout_negative_row)
{
    reset();
    struct layout_claim c[] = {row("a", 1, 0, -1), row("far", 1, 1, 99), row("far2", 1, 2, -99)};
    struct layout_out o[3];
    struct rect m;
    layout_compute(24, 80, c, 3, NULL, o, &m);
    RECT_IS(o[0].rect, 23, 0, 1, 80);
    RECT_IS(o[1].rect, 0, 0, 0, 0);
    CHECK(!o[1].lost);
    RECT_IS(o[2].rect, 0, 0, 0, 0);
    CHECK(!o[2].lost);
    RECT_IS(m, 0, 0, 23, 80);
}

TEST(layout_edge_skips_absolute)
{
    reset();
    struct layout_claim c[] = {row("a", 1, 0, 23), edge("s", 1, 1, AXON_EDGE_BOTTOM, 1)};
    struct layout_out o[2];
    struct rect m;
    layout_compute(24, 80, c, 2, NULL, o, &m);
    RECT_IS(o[1].rect, 22, 0, 1, 80);
    RECT_IS(m, 0, 0, 22, 80);
}

TEST(layout_corner_by_priority)
{
    reset();
    struct layout_claim c[] = {edge("b", 10, 0, AXON_EDGE_BOTTOM, 1), edge("l", 1, 1, AXON_EDGE_LEFT, 20)};
    struct layout_out o[2];
    struct rect m;
    layout_compute(24, 80, c, 2, NULL, o, &m);
    RECT_IS(o[0].rect, 23, 0, 1, 80);
    RECT_IS(o[1].rect, 0, 0, 23, 20);
    RECT_IS(m, 0, 20, 23, 60);
    c[0].priority = 1;
    c[1].priority = 10;
    layout_compute(24, 80, c, 2, NULL, o, &m);
    RECT_IS(o[1].rect, 0, 0, 24, 20);
    RECT_IS(o[0].rect, 23, 20, 1, 60);
}

TEST(layout_main_largest_band)
{
    reset();
    struct layout_claim c[] = {row("a", 1, 0, 10)};
    struct layout_out o[1];
    struct rect m;
    layout_compute(24, 80, c, 1, NULL, o, &m);
    RECT_IS(m, 11, 0, 13, 80);
}

TEST(layout_tiny_one_row)
{
    reset();
    struct layout_claim c[] = {edge("s", 1, 0, AXON_EDGE_BOTTOM, 1)};
    struct layout_out o[1];
    struct rect m;
    layout_compute(1, 80, c, 1, NULL, o, &m);
    RECT_IS(o[0].rect, 0, 0, 1, 80);
    RECT_IS(m, 0, 0, 0, 0);
}

TEST(layout_tiny_zero)
{
    reset();
    struct layout_claim c[] = {edge("s", 1, 0, AXON_EDGE_BOTTOM, 1), row("r", 1, 1, 0),
                               edge("l", 1, 2, AXON_EDGE_LEFT, 3), edge("z", 1, 3, AXON_EDGE_TOP, 0)};
    struct layout_out o[4];
    struct rect m;
    layout_compute(0, 0, c, 4, NULL, o, &m);
    for (int i = 0; i < 4; i++) {
        RECT_IS(o[i].rect, 0, 0, 0, 0);
        CHECK(!o[i].lost);
    }
    RECT_IS(m, 0, 0, 0, 0);
    layout_compute(0, 0, NULL, 0, NULL, o, &m);
}

TEST(layout_resize_recompute)
{
    reset();
    struct layout_claim c[] = {edge("s", 1, 0, AXON_EDGE_BOTTOM, 1), row("t", 1, 1, 0)};
    struct layout_out o[2];
    struct rect m;
    layout_compute(24, 80, c, 2, NULL, o, &m);
    RECT_IS(o[0].rect, 23, 0, 1, 80);
    RECT_IS(m, 1, 0, 22, 80);
    layout_compute(10, 80, c, 2, NULL, o, &m);
    RECT_IS(o[0].rect, 9, 0, 1, 80);
    RECT_IS(m, 1, 0, 8, 80);
}

int main(void)
{
    RUN(layout_bottom_stack);
    RUN(layout_absolute_conflict_priority);
    RUN(layout_absolute_conflict_config);
    RUN(layout_absolute_equal_first_wins);
    RUN(layout_negative_row);
    RUN(layout_edge_skips_absolute);
    RUN(layout_corner_by_priority);
    RUN(layout_main_largest_band);
    RUN(layout_tiny_one_row);
    RUN(layout_tiny_zero);
    RUN(layout_resize_recompute);
    layout_reset_diag();
    return TEST_EXIT();
}
