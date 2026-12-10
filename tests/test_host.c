#define _GNU_SOURCE
#include "kernel.h"
#include "loop.h"
#include "registry.h"
#include "test.h"

#include <poll.h>
#include <stdlib.h>
#include <unistd.h>

struct fixture {
    struct kernel k;
    struct axon_plugin_desc da, db;
    struct candidate ca, cb;
    struct plugin_rec ra, rb;
};

static void setup(struct fixture *f) {
    *f = (struct fixture){0};
    f->k.reg = registry_new(NULL);
    f->k.loop = loop_new();
    f->da = (struct axon_plugin_desc){.size = sizeof(struct axon_plugin_desc),
                                      .abi_major = AXON_ABI_MAJOR,
                                      .abi_minor = AXON_ABI_MINOR,
                                      .name = "a",
                                      .version = "1"};
    f->db = f->da;
    f->db.name = "b";
    f->ca = (struct candidate){.desc = &f->da};
    f->cb = (struct candidate){.desc = &f->db};
    f->ra.cand = &f->ca;
    f->rb.cand = &f->cb;
    host_init(&f->ra, &f->k);
    host_init(&f->rb, &f->k);
}

static void teardown(struct fixture *f) {
    host_free_hooks(&f->k);
    free(f->k.regions);
    struct plugin_rec *recs[] = {&f->ra, &f->rb};
    for (size_t i = 0; i < 2; i++) {
        free(recs[i]->section);
        free(recs[i]->done_provides);
        free(recs[i]->done_replaces);
        free(recs[i]->done_wraps);
    }
    loop_free(f->k.loop);
    registry_free(f->k.reg);
}

TEST(claim_region_checks_spec_size) {
    struct fixture f;
    setup(&f);
    const struct axon_host *h = &f.ra.host;
    struct axon_region_spec ok = {.size = sizeof(struct axon_region_spec),
                                  .kind = AXON_REGION_EDGE,
                                  .edge = AXON_EDGE_TOP,
                                  .thickness = 1};
    CHECK(h->claim_region(h, &ok, NULL, NULL) > 0);
    struct axon_region_spec zero = ok;
    zero.size = 0;
    CHECK_INT(h->claim_region(h, &zero, NULL, NULL), -1);
    struct axon_region_spec small = ok;
    small.size = sizeof(struct axon_region_spec) - 1;
    CHECK_INT(h->claim_region(h, &small, NULL, NULL), -1);
    struct axon_region_spec big = ok; /* a newer, larger spec is accepted */
    big.size = sizeof(struct axon_region_spec) + 8;
    CHECK(h->claim_region(h, &big, NULL, NULL) > 0);
    teardown(&f);
}

static void on_fd(const struct axon_host *h, int fd, uint32_t revents, void *ud) {
    (void)h;
    (void)fd;
    (void)revents;
    (void)ud;
}

static void on_fd2(const struct axon_host *h, int fd, uint32_t revents, void *ud) {
    on_fd(h, fd, revents, ud);
}

TEST(watch_fd_conflict) {
    struct fixture f;
    setup(&f);
    int p[2];
    CHECK(pipe(p) == 0);
    const struct axon_host *ha = &f.ra.host, *hb = &f.rb.host;
    CHECK_INT(ha->watch_fd(ha, p[0], POLLIN, on_fd, NULL), AXON_OK);
    CHECK_INT(hb->watch_fd(hb, p[0], POLLIN, on_fd2, NULL), AXON_ERR_CONFLICT);
    CHECK(f.k.hooks && f.k.hooks->rec == &f.ra && f.k.hooks->fd_fn == on_fd);
    /* the owner may re-watch its own fd */
    CHECK_INT(ha->watch_fd(ha, p[0], POLLIN, on_fd2, NULL), AXON_OK);
    CHECK(f.k.hooks && f.k.hooks->rec == &f.ra && f.k.hooks->fd_fn == on_fd2);
    ha->unwatch_fd(ha, p[0]);
    CHECK(f.k.hooks == NULL);
    CHECK_INT(hb->watch_fd(hb, p[0], POLLIN, on_fd, NULL), AXON_OK);
    close(p[0]);
    close(p[1]);
    teardown(&f);
}

int main(void) {
    RUN(claim_region_checks_spec_size);
    RUN(watch_fd_conflict);
    return TEST_EXIT();
}
