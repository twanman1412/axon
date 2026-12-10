#include "config.h"
#include "diag.h"
#include "registry.h"
#include "test.h"
#include <axon/axon.h>

struct fvt {
    uint32_t size;
    int (*fn)(const struct axon_service_ref *next, void *self);
};

static int order[8];
static int norder;

static int base_fn(const struct axon_service_ref *next, void *self) {
    (void)next;
    order[norder++] = *(int *)self;
    return 100;
}
/* a wrapper's self: id first (as for the base), then the ref reg_wrap returned */
struct wself {
    int id;
    const struct axon_service_ref *next;
};

static int wrap_fn(const struct axon_service_ref *head, void *self) {
    (void)head;
    struct wself *w = self;
    order[norder++] = w->id;
    const struct axon_service_ref *next = w->next;
    const struct fvt *vt = next->vtable;
    return vt->fn(next, next->self) + 1;
}
static const struct fvt base_vt = {sizeof(struct fvt), base_fn};
static const struct fvt base2_vt = {sizeof(struct fvt), base_fn};
static const struct fvt wrap_vt = {sizeof(struct fvt), wrap_fn};

static struct owner mk(const char *n, int32_t p) {
    return (struct owner){n, p, NULL};
}

static int call(const struct axon_service_ref *ref) {
    norder = 0;
    const struct fvt *vt = ref->vtable;
    return vt->fn(ref, ref->self);
}

TEST(reg_get_returns_base) {
    struct registry *r = registry_new(NULL);
    struct owner a = mk("a", 0);
    int id = 1;
    CHECK_INT(reg_provide(r, &a, "svc", 1, 2, &base_vt, &id), AXON_OK);
    const struct axon_service_ref *ref = reg_get(r, "svc", 1, 2);
    CHECK(ref != NULL);
    CHECK(ref && ref->vtable == &base_vt && ref->self == &id);
    CHECK(reg_get(r, "svc", 2, 0) == NULL);
    CHECK(reg_get(r, "nope", 1, 0) == NULL);
    registry_free(r);
}

TEST(reg_get_minor_too_low) {
    struct registry *r = registry_new(NULL);
    struct owner a = mk("a", 0);
    CHECK_INT(reg_provide(r, &a, "svc", 1, 0, &base_vt, NULL), AXON_OK);
    CHECK(reg_get(r, "svc", 1, 1) == NULL);
    CHECK(reg_get(r, "svc", 1, 0) != NULL);
    registry_free(r);
}

TEST(reg_wrap_calls_through) {
    struct registry *r = registry_new(NULL);
    struct owner a = mk("a", 0), w = mk("w", 1);
    int ida = 1;
    struct wself idw = {2, NULL};
    reg_provide(r, &a, "svc", 1, 0, &base_vt, &ida);
    const struct axon_service_ref *next = idw.next = reg_wrap(r, &w, "svc", 1, &wrap_vt, &idw);
    CHECK(next != NULL);
    CHECK(next && next->vtable == &base_vt && next->self == &ida);
    const struct axon_service_ref *head = reg_get(r, "svc", 1, 0);
    CHECK(head && head->vtable == &wrap_vt);
    CHECK_INT(call(head), 101);
    CHECK_INT(norder, 2);
    CHECK_INT(order[0], 2);
    CHECK_INT(order[1], 1);
    CHECK(reg_wrap(r, &w, "none", 1, &wrap_vt, &idw) == NULL);
    registry_free(r);
}

TEST(reg_wrap_priority_order) {
    struct registry *r = registry_new(NULL);
    struct owner a = mk("a", 0), w5 = mk("w5", 5), w1 = mk("w1", 1);
    int ida = 1;
    struct wself id5 = {5, NULL}, id1 = {6, NULL};
    reg_provide(r, &a, "svc", 1, 0, &base_vt, &ida);
    const struct axon_service_ref *n5 = id5.next = reg_wrap(r, &w5, "svc", 1, &wrap_vt, &id5);
    CHECK(n5 && n5->self == &ida);
    const struct axon_service_ref *n1 = id1.next = reg_wrap(r, &w1, "svc", 1, &wrap_vt, &id1);
    CHECK(n1 && n1->self == &ida);
    CHECK(n5 && n5->vtable == &wrap_vt && n5->self == &id1);
    CHECK_INT(call(reg_get(r, "svc", 1, 0)), 102);
    CHECK_INT(norder, 3);
    CHECK_INT(order[0], 5);
    CHECK_INT(order[1], 6);
    CHECK_INT(order[2], 1);
    registry_free(r);
}

TEST(reg_get_ref_stable) {
    struct registry *r = registry_new(NULL);
    struct owner a = mk("a", 0), w = mk("w", 1);
    int ida = 1;
    struct wself idw = {2, NULL};
    reg_provide(r, &a, "svc", 1, 0, &base_vt, &ida);
    const struct axon_service_ref *before = reg_get(r, "svc", 1, 0);
    CHECK(before->vtable == &base_vt);
    reg_wrap(r, &w, "svc", 1, &wrap_vt, &idw);
    const struct axon_service_ref *after = reg_get(r, "svc", 1, 0);
    CHECK(before == after);
    CHECK(after->vtable == &wrap_vt && after->self == &idw);
    registry_free(r);
}

TEST(reg_replace_keeps_wrappers) {
    struct registry *r = registry_new(NULL);
    struct owner a = mk("a", 0), b = mk("b", 1), w = mk("w", 1);
    int ida = 1, idb = 3;
    struct wself idw = {2, NULL};
    reg_provide(r, &a, "svc", 1, 0, &base_vt, &ida);
    const struct axon_service_ref *next = idw.next = reg_wrap(r, &w, "svc", 1, &wrap_vt, &idw);
    CHECK_INT(reg_replace(r, &b, "svc", 1, 1, &base2_vt, &idb), AXON_OK);
    CHECK(next->vtable == &base2_vt && next->self == &idb);
    CHECK_INT(call(reg_get(r, "svc", 1, 1)), 101);
    CHECK_INT(order[1], 3);
    CHECK_INT(reg_replace(r, &b, "svc", 1, 1, &base2_vt, &idb), AXON_ERR_CONFLICT);
    registry_free(r);
}

TEST(reg_replace_without_base) {
    struct registry *r = registry_new(NULL);
    struct owner b = mk("b", 1);
    int idb = 3;
    CHECK_INT(reg_replace(r, &b, "svc", 1, 0, &base_vt, &idb), AXON_OK);
    CHECK(reg_get(r, "svc", 1, 0) != NULL);
    CHECK_INT(reg_provide(r, &b, "svc", 1, 0, &base_vt, &idb), AXON_ERR_CONFLICT);
    registry_free(r);
}

TEST(reg_provide_twice_conflict) {
    struct registry *r = registry_new(NULL);
    struct owner a = mk("a", 0);
    CHECK_INT(reg_provide(r, &a, "svc", 1, 0, &base_vt, NULL), AXON_OK);
    CHECK_INT(reg_provide(r, &a, "svc", 1, 0, &base_vt, NULL), AXON_ERR_CONFLICT);
    CHECK_INT(reg_provide(r, &a, "svc", 2, 0, &base_vt, NULL), AXON_OK);
    registry_free(r);
}

static int cmd_calls;
static const struct axon_host *cmd_host;
static const char *cmd_args;
static int cmd_fn(const struct axon_host *h, const char *args, void *ud) {
    cmd_calls++;
    cmd_host = h;
    cmd_args = args;
    return *(int *)ud;
}

TEST(reg_command_runs) {
    struct registry *r = registry_new(NULL);
    struct axon_host host = {0};
    struct owner a = {"a", 0, &host};
    int ret = 7;
    cmd_calls = 0;
    CHECK_INT(reg_command_add(r, &a, "go", cmd_fn, &ret), AXON_OK);
    CHECK_INT(reg_command_run(r, "go", "xyz"), 7);
    CHECK_INT(cmd_calls, 1);
    CHECK(cmd_host == &host);
    CHECK_STR(cmd_args, "xyz");
    registry_free(r);
}

TEST(reg_command_higher_takes_over) {
    diag_reset();
    struct registry *r = registry_new(NULL);
    struct owner lo = mk("lo", 1), hi = mk("hi", 5);
    int one = 1, two = 2;
    CHECK_INT(reg_command_add(r, &lo, "go", cmd_fn, &one), AXON_OK);
    CHECK_INT(reg_command_add(r, &hi, "go", cmd_fn, &two), AXON_OK);
    CHECK_INT(reg_command_run(r, "go", ""), 2);
    CHECK_INT(diag_count(), 1);
    CHECK_STR(diag_get(0), "lo command go lost to hi");
    registry_free(r);
    diag_reset();
}

TEST(reg_command_equal_first_wins) {
    diag_reset();
    struct registry *r = registry_new(NULL);
    struct owner a = mk("a", 3), b = mk("b", 3);
    int one = 1, two = 2;
    CHECK_INT(reg_command_add(r, &a, "go", cmd_fn, &one), AXON_OK);
    CHECK_INT(reg_command_add(r, &b, "go", cmd_fn, &two), AXON_ERR_CONFLICT);
    CHECK_INT(reg_command_run(r, "go", ""), 1);
    CHECK_INT(diag_count(), 1);
    CHECK_STR(diag_get(0), "b command go lost to a");
    registry_free(r);
    diag_reset();
}

TEST(reg_command_config_winner) {
    diag_reset();
    struct config *cfg = config_parse("[conflicts]\ncommand.go = lo\n");
    struct registry *r = registry_new(cfg);
    struct owner lo = mk("lo", 1), hi = mk("hi", 5);
    int one = 1, two = 2;
    /* winner registered second */
    CHECK_INT(reg_command_add(r, &hi, "go", cmd_fn, &two), AXON_OK);
    CHECK_INT(reg_command_add(r, &lo, "go", cmd_fn, &one), AXON_OK);
    CHECK_INT(reg_command_run(r, "go", ""), 1);
    CHECK_STR(diag_get(0), "hi command go lost to lo");
    registry_free(r);
    /* winner registered first */
    diag_reset();
    r = registry_new(cfg);
    CHECK_INT(reg_command_add(r, &lo, "go", cmd_fn, &one), AXON_OK);
    CHECK_INT(reg_command_add(r, &hi, "go", cmd_fn, &two), AXON_ERR_CONFLICT);
    CHECK_INT(reg_command_run(r, "go", ""), 1);
    CHECK_STR(diag_get(0), "hi command go lost to lo");
    registry_free(r);
    config_free(cfg);
    diag_reset();
}

TEST(reg_command_unknown) {
    struct registry *r = registry_new(NULL);
    CHECK_INT(reg_command_run(r, "nope", ""), AXON_ERR_NOT_FOUND);
    registry_free(r);
}

static int ev_log[8];
static int nev;
static int ev_fn(const struct axon_host *h, const char *event, const void *payload, void *ud) {
    (void)h;
    (void)event;
    (void)payload;
    int *cfg = ud; /* {id, return} */
    ev_log[nev++] = cfg[0];
    return cfg[1];
}

TEST(reg_emit_priority_and_consume) {
    struct registry *r = registry_new(NULL);
    struct owner o1 = mk("o1", 1), o10 = mk("o10", 10), o5 = mk("o5", 5);
    int c1[2] = {1, AXON_CONTINUE}, c10[2] = {10, AXON_CONSUMED}, c5[2] = {5, AXON_CONTINUE};
    reg_subscribe(r, &o1, "e", ev_fn, c1);
    reg_subscribe(r, &o10, "e", ev_fn, c10);
    nev = 0;
    CHECK_INT(reg_emit(r, "e", NULL), AXON_CONSUMED);
    CHECK_INT(nev, 1);
    CHECK_INT(ev_log[0], 10);
    CHECK_INT(reg_emit(r, "other", NULL), AXON_CONTINUE);
    /* non-consuming: priority desc, then subscription order */
    c10[1] = 5; /* unknown value counts as continue */
    reg_subscribe(r, &o5, "e", ev_fn, c5);
    struct owner o5b = mk("o5b", 5);
    int c5b[2] = {55, AXON_CONTINUE};
    reg_subscribe(r, &o5b, "e", ev_fn, c5b);
    nev = 0;
    CHECK_INT(reg_emit(r, "e", NULL), AXON_CONTINUE);
    CHECK_INT(nev, 4);
    CHECK_INT(ev_log[0], 10);
    CHECK_INT(ev_log[1], 5);
    CHECK_INT(ev_log[2], 55);
    CHECK_INT(ev_log[3], 1);
    registry_free(r);
}

static struct registry *g_reg;
static struct owner g_late;
static int g_late_cfg[2] = {99, AXON_CONTINUE};
static int sub_in_emit(const struct axon_host *h, const char *event, const void *payload, void *ud) {
    (void)h;
    (void)payload;
    ev_log[nev++] = 1;
    reg_subscribe(g_reg, &g_late, event, ev_fn, ud);
    return AXON_CONTINUE;
}

TEST(reg_subscribe_during_emit_deferred) {
    struct registry *r = registry_new(NULL);
    g_reg = r;
    g_late = mk("late", 10); /* would run first if it were live */
    struct owner o = mk("o", 1);
    reg_subscribe(r, &o, "e", sub_in_emit, g_late_cfg);
    nev = 0;
    reg_emit(r, "e", NULL);
    CHECK_INT(nev, 1);
    nev = 0;
    reg_emit(r, "e", NULL);
    CHECK_INT(ev_log[0], 99);
    CHECK(nev >= 2);
    registry_free(r);
}

static int nested_depth;
static int nested_fn(const struct axon_host *h, const char *event, const void *payload, void *ud) {
    (void)h;
    (void)payload;
    (void)ud;
    nev++;
    if (nested_depth++ == 0)
        reg_emit(g_reg, event, NULL);
    return AXON_CONTINUE;
}

TEST(reg_emit_nested) {
    struct registry *r = registry_new(NULL);
    g_reg = r;
    struct owner o = mk("o", 1);
    reg_subscribe(r, &o, "e", nested_fn, NULL);
    nev = 0;
    nested_depth = 0;
    reg_emit(r, "e", NULL);
    CHECK_INT(nev, 2);
    registry_free(r);
}

TEST(reg_remove_owner_rolls_back) {
    struct registry *r = registry_new(NULL);
    struct owner a = mk("a", 0), b = mk("b", 5), c = mk("c", 3);
    int ida = 1, idc = 3;
    struct wself wb = {2, NULL};
    reg_provide(r, &a, "svc", 1, 0, &base_vt, &ida);
    const struct axon_service_ref *head = reg_get(r, "svc", 1, 0);
    wb.next = reg_wrap(r, &b, "svc", 1, &wrap_vt, &wb);
    CHECK_INT(call(head), 101);
    /* removing a wrapper relinks the chain */
    reg_remove_owner(r, &b);
    CHECK(head->vtable == &base_vt && head->self == &ida);
    /* removing a replacer restores the replaced base */
    CHECK_INT(reg_replace(r, &c, "svc", 1, 2, &base2_vt, &idc), AXON_OK);
    CHECK(head->vtable == &base2_vt && head->self == &idc);
    CHECK(reg_get(r, "svc", 1, 2) != NULL);
    reg_remove_owner(r, &c);
    CHECK(head->vtable == &base_vt && head->self == &ida);
    CHECK(reg_get(r, "svc", 1, 2) == NULL);
    CHECK(reg_get(r, "svc", 1, 0) == head);
    /* removing the provider leaves no service; it can be provided again */
    reg_remove_owner(r, &a);
    CHECK(reg_get(r, "svc", 1, 0) == NULL);
    CHECK_INT(reg_provide(r, &c, "svc", 1, 0, &base2_vt, &idc), AXON_OK);
    /* commands and subscriptions go too */
    int ret = 4;
    int cfg[2] = {7, AXON_CONSUMED};
    reg_command_add(r, &b, "go", cmd_fn, &ret);
    reg_subscribe(r, &b, "e", ev_fn, cfg);
    reg_remove_owner(r, &b);
    CHECK_INT(reg_command_run(r, "go", ""), AXON_ERR_NOT_FOUND);
    CHECK_INT(reg_emit(r, "e", NULL), AXON_CONTINUE);
    registry_free(r);
}

TEST(reg_head_owner_tracks_outermost) {
    struct registry *r = registry_new(NULL);
    struct owner a = mk("a", 0), w5 = mk("w5", 5), w1 = mk("w1", 1), c = mk("c", 3);
    int ida = 1, idc = 3;
    struct wself id5 = {5, NULL}, id1 = {6, NULL};
    CHECK(reg_head_owner(r, "svc", 1) == NULL);
    reg_provide(r, &a, "svc", 1, 0, &base_vt, &ida);
    CHECK(reg_head_owner(r, "svc", 1) == &a);
    CHECK(reg_head_owner(r, "svc", 2) == NULL);
    id5.next = reg_wrap(r, &w5, "svc", 1, &wrap_vt, &id5);
    CHECK(reg_head_owner(r, "svc", 1) == &w5);
    id1.next = reg_wrap(r, &w1, "svc", 1, &wrap_vt, &id1); /* inserted beneath w5 */
    CHECK(reg_head_owner(r, "svc", 1) == &w5);
    reg_remove_owner(r, &w5);
    CHECK(reg_head_owner(r, "svc", 1) == &w1);
    reg_remove_owner(r, &w1);
    CHECK(reg_head_owner(r, "svc", 1) == &a);
    reg_replace(r, &c, "svc", 1, 0, &base2_vt, &idc);
    CHECK(reg_head_owner(r, "svc", 1) == &c);
    reg_remove_owner(r, &c);
    CHECK(reg_head_owner(r, "svc", 1) == &a);
    reg_remove_owner(r, &a);
    CHECK(reg_head_owner(r, "svc", 1) == NULL);
    registry_free(r);
}

int main(void) {
    RUN(reg_get_returns_base);
    RUN(reg_get_minor_too_low);
    RUN(reg_wrap_calls_through);
    RUN(reg_wrap_priority_order);
    RUN(reg_get_ref_stable);
    RUN(reg_replace_keeps_wrappers);
    RUN(reg_replace_without_base);
    RUN(reg_provide_twice_conflict);
    RUN(reg_command_runs);
    RUN(reg_command_higher_takes_over);
    RUN(reg_command_equal_first_wins);
    RUN(reg_command_config_winner);
    RUN(reg_command_unknown);
    RUN(reg_emit_priority_and_consume);
    RUN(reg_subscribe_during_emit_deferred);
    RUN(reg_emit_nested);
    RUN(reg_remove_owner_rolls_back);
    RUN(reg_head_owner_tracks_outermost);
    return TEST_EXIT();
}
