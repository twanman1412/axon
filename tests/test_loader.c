#include "diag.h"
#include "loader.h"
#include "test.h"

#include <stdlib.h>
#include <unistd.h>

#define D(...) ((const struct axon_service_decl[]){__VA_ARGS__, {0}})
#define S(n, M, m) {n, M, m}

static struct axon_plugin_desc mk(const char *name, int32_t prio) {
    struct axon_plugin_desc d = {.size = sizeof(struct axon_plugin_desc),
                                 .abi_major = AXON_ABI_MAJOR,
                                 .abi_minor = AXON_ABI_MINOR,
                                 .name = name,
                                 .version = "1",
                                 .priority = prio};
    return d;
}

static struct candidate cand(const struct axon_plugin_desc *d) {
    return (struct candidate){.desc = d, .file = NULL, .priority = d->priority, .dl = NULL};
}


TEST(resolve_dep_order) {
    struct axon_plugin_desc a = mk("a", 10), b = mk("b", 0);
    a.provides = D(S("svc", 1, 0));
    b.deps = D(S("svc", 1, 0));
    struct candidate c[] = {cand(&b), cand(&a)};
    size_t order[2];
    diag_reset();
    size_t cnt = loader_resolve(c, 2, NULL, order);
    CHECK_INT(cnt, 2);
    CHECK_INT(order[0], 1);
    CHECK_INT(order[1], 0);
    CHECK_INT(diag_count(), 0);
}

TEST(resolve_priority_ties) {
    struct axon_plugin_desc a = mk("a", 5), b = mk("b", 1);
    struct candidate c[] = {cand(&a), cand(&b)};
    size_t order[2];
    CHECK_INT(loader_resolve(c, 2, NULL, order), 2);
    CHECK_INT(order[0], 1);
    CHECK_INT(order[1], 0);
}

TEST(resolve_missing_dep_propagates) {
    struct axon_plugin_desc b = mk("b", 0), cc = mk("c", 0);
    b.deps = D(S("nothing", 1, 0));
    b.provides = D(S("bsvc", 1, 0));
    cc.deps = D(S("bsvc", 1, 0));
    struct candidate c[] = {cand(&b), cand(&cc)};
    size_t order[2];
    diag_reset();
    CHECK_INT(loader_resolve(c, 2, NULL, order), 0);
    CHECK_INT(diag_count(), 2);
    CHECK_STR(diag_get(0), "b skipped: nothing v1 missing");
    CHECK_STR(diag_get(1), "c skipped: bsvc v1 missing");
    diag_reset();
}

TEST(resolve_min_minor) {
    struct axon_plugin_desc a = mk("a", 0), b = mk("b", 0);
    a.provides = D(S("svc", 1, 1));
    b.deps = D(S("svc", 1, 2));
    struct candidate c[] = {cand(&a), cand(&b)};
    size_t order[2];
    diag_reset();
    CHECK_INT(loader_resolve(c, 2, NULL, order), 1);
    CHECK_STR(diag_get(0), "b skipped: svc v1 missing");
    diag_reset();
}

TEST(resolve_provider_conflict_priority) {
    struct axon_plugin_desc a = mk("a", 1), b = mk("b", 5);
    a.provides = D(S("svc", 1, 0));
    b.provides = D(S("svc", 1, 0));
    struct candidate c[] = {cand(&a), cand(&b)};
    size_t order[2];
    diag_reset();
    CHECK_INT(loader_resolve(c, 2, NULL, order), 1);
    CHECK_INT(order[0], 1);
    CHECK_INT(diag_count(), 1);
    CHECK_STR(diag_get(0), "a skipped: conflicts with b over svc v1");
    diag_reset();
}

TEST(resolve_provider_conflict_tie_both_skipped) {
    struct axon_plugin_desc a = mk("a", 3), b = mk("b", 3);
    a.provides = D(S("svc", 1, 0));
    b.provides = D(S("svc", 1, 0));
    struct candidate c[] = {cand(&a), cand(&b)};
    size_t order[2];
    diag_reset();
    CHECK_INT(loader_resolve(c, 2, NULL, order), 0);
    CHECK_INT(diag_count(), 2);
    CHECK_STR(diag_get(0), "a skipped: tie with b over svc v1");
    CHECK_STR(diag_get(1), "b skipped: tie with a over svc v1");
    diag_reset();
}

TEST(resolve_provider_conflict_config) {
    struct axon_plugin_desc a = mk("a", 1), b = mk("b", 5);
    a.provides = D(S("svc", 1, 0));
    b.provides = D(S("svc", 1, 0));
    struct candidate c[] = {cand(&a), cand(&b)};
    struct config *cfg = config_parse("[conflicts]\nservice.svc = a\n");
    size_t order[2];
    diag_reset();
    CHECK_INT(loader_resolve(c, 2, cfg, order), 1);
    CHECK_INT(order[0], 0);
    CHECK_STR(diag_get(0), "b skipped: conflicts with a over svc v1");
    config_free(cfg);
    diag_reset();
}

TEST(resolve_wrap_after_base) {
    struct axon_plugin_desc p = mk("p", 50), w = mk("w", -5);
    p.provides = D(S("svc", 1, 0));
    w.wraps = D(S("svc", 1, 0));
    struct candidate c[] = {cand(&w), cand(&p)};
    size_t order[2];
    CHECK_INT(loader_resolve(c, 2, NULL, order), 2);
    CHECK_INT(order[0], 1);
    CHECK_INT(order[1], 0);
}

TEST(resolve_replace_without_provider_ok) {
    struct axon_plugin_desc r = mk("r", 0), user = mk("u", 0);
    r.replaces = D(S("svc", 1, 0));
    user.deps = D(S("svc", 1, 0));
    struct candidate c[] = {cand(&user), cand(&r)};
    size_t order[2];
    diag_reset();
    CHECK_INT(loader_resolve(c, 2, NULL, order), 2);
    CHECK_INT(order[0], 1);
    CHECK_INT(diag_count(), 0);
}

TEST(resolve_replace_after_provider) {
    struct axon_plugin_desc p = mk("p", 9), r = mk("r", -9);
    p.provides = D(S("svc", 1, 0));
    r.replaces = D(S("svc", 1, 0));
    struct candidate c[] = {cand(&r), cand(&p)};
    size_t order[2];
    CHECK_INT(loader_resolve(c, 2, NULL, order), 2);
    CHECK_INT(order[0], 1);
}

TEST(resolve_cycle) {
    struct axon_plugin_desc a = mk("a", 0), b = mk("b", 0), ok = mk("ok", 0);
    a.provides = D(S("sa", 1, 0));
    a.deps = D(S("sb", 1, 0));
    b.provides = D(S("sb", 1, 0));
    b.deps = D(S("sa", 1, 0));
    struct candidate c[] = {cand(&a), cand(&b), cand(&ok)};
    size_t order[3];
    diag_reset();
    CHECK_INT(loader_resolve(c, 3, NULL, order), 1);
    CHECK_INT(order[0], 2);
    CHECK_INT(diag_count(), 2);
    CHECK_STR(diag_get(0), "a skipped: dependency cycle");
    CHECK_STR(diag_get(1), "b skipped: dependency cycle");
    diag_reset();
}

TEST(resolve_kernel_first) {
    struct axon_plugin_desc k = mk("axon", INT32_MIN), p = mk("p", -100);
    k.provides = D(S("buffer", 1, 0), S("view", 1, 0));
    p.deps = D(S("buffer", 1, 0));
    struct candidate c[] = {cand(&p), cand(&k)};
    size_t order[2];
    diag_reset();
    CHECK_INT(loader_resolve(c, 2, NULL, order), 2);
    CHECK_INT(order[0], 1);
    CHECK_INT(order[1], 0);
    CHECK_INT(diag_count(), 0);
}

TEST(deps_met) {
    struct axon_plugin_desc a = mk("a", 0), b = mk("b", 0);
    a.provides = D(S("svc", 1, 0));
    b.deps = D(S("svc", 1, 0));
    struct candidate c[] = {cand(&a), cand(&b)};
    bool inited[2] = {false, false};
    CHECK(!loader_deps_met(&c[1], inited, c, 2));
    inited[0] = true;
    CHECK(loader_deps_met(&c[1], inited, c, 2));
    CHECK(loader_deps_met(&c[0], inited, c, 2));
}

TEST(discover_fixtures) {
    diag_reset();
    struct config *cfg = config_parse("");
    struct candidate *out = NULL;
    size_t n = loader_discover(AXON_FIXTURE_DIR, cfg, &out);
    CHECK_INT(n, 1);
    if (n == 1) {
        CHECK_STR(out[0].desc->name, "fx_ok");
        CHECK_STR(out[0].file, "fx_ok.so");
    }
    CHECK_INT(diag_count(), 3);
    CHECK_STR(diag_get(0), "fx_abi_bad.so skipped: built for ABI 99.0, axon has 0.1");
    CHECK_STR(diag_get(1), "fx_not_plugin.so skipped: not an axon plugin");
    CHECK_STR(diag_get(2), "fx_size_bad.so skipped: bad descriptor size");
    loader_free(out, n);
    config_free(cfg);
    diag_reset();
}

TEST(discover_priority_override) {
    diag_reset();
    struct config *cfg = config_parse("[plugin.fx_ok]\npriority = 7\n");
    struct candidate *out = NULL;
    size_t n = loader_discover(AXON_FIXTURE_DIR, cfg, &out);
    CHECK_INT(n, 1);
    if (n == 1)
        CHECK_INT(out[0].priority, 7);
    loader_free(out, n);
    config_free(cfg);
    cfg = config_parse("[plugin.fx_ok]\npriority = abc\n");
    diag_reset();
    n = loader_discover(AXON_FIXTURE_DIR, cfg, &out);
    CHECK_INT(n, 1);
    if (n == 1)
        CHECK_INT(out[0].priority, 0);
    CHECK_INT(diag_count(), 4);
    CHECK_STR(diag_get(2), "config: plugin.fx_ok priority is not a number");
    loader_free(out, n);
    config_free(cfg);
    diag_reset();
}

TEST(discover_disabled) {
    /* Directory holding only fx_ok, so a disabled plugin leaves nothing to report. */
    char tmpl[] = "/tmp/axon-loader-XXXXXX";
    char *dir = mkdtemp(tmpl);
    CHECK(dir != NULL);
    if (!dir)
        return;
    char link[256];
    snprintf(link, sizeof link, "%s/fx_ok.so", dir);
    CHECK(symlink(AXON_FIXTURE_DIR "/fx_ok.so", link) == 0);
    diag_reset();
    struct config *cfg = config_parse("[plugin.fx_ok]\nenabled = false\n");
    struct candidate *out = NULL;
    size_t n = loader_discover(dir, cfg, &out);
    CHECK_INT(n, 0);
    CHECK_INT(diag_count(), 0);
    loader_free(out, n);
    config_free(cfg);
    unlink(link);
    rmdir(dir);
}

TEST(discover_cxx_plugin) {
    diag_reset();
    struct candidate *out = NULL;
    size_t n = loader_discover(AXON_CXX_FIXTURE_DIR, NULL, &out);
    CHECK_INT(n, 1);
    if (n == 1)
        CHECK_STR(out[0].desc->name, "fx_cxx");
    CHECK_INT(diag_count(), 0);
    for (size_t i = 0; i < diag_count(); i++)
        fprintf(stderr, "  diag: %s\n", diag_get(i));
    loader_free(out, n);
    diag_reset();
}

TEST(discover_missing_dir) {
    diag_reset();
    struct candidate *out = (struct candidate *)1;
    CHECK_INT(loader_discover("/nonexistent/axon-plugins", NULL, &out), 0);
    CHECK_INT(diag_count(), 0);
    loader_free(out, 0);
}

int main(void) {
    RUN(resolve_dep_order);
    RUN(resolve_priority_ties);
    RUN(resolve_missing_dep_propagates);
    RUN(resolve_min_minor);
    RUN(resolve_provider_conflict_priority);
    RUN(resolve_provider_conflict_tie_both_skipped);
    RUN(resolve_provider_conflict_config);
    RUN(resolve_wrap_after_base);
    RUN(resolve_replace_without_provider_ok);
    RUN(resolve_replace_after_provider);
    RUN(resolve_cycle);
    RUN(resolve_kernel_first);
    RUN(deps_met);
    RUN(discover_fixtures);
    RUN(discover_priority_override);
    RUN(discover_disabled);
    RUN(discover_cxx_plugin);
    RUN(discover_missing_dir);
    return TEST_EXIT();
}
