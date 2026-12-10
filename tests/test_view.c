#define _POSIX_C_SOURCE 200809L
#include "buffer.h"
#include "kernel.h"
#include "registry.h"
#include "test.h"
#include <axon/view.h>
#include <locale.h>
#include <stdlib.h>
#include <unistd.h>

/* ---- fake host: records draw_text / set_cursor ---- */

#define MAXCALLS 64

static uint32_t fake_rows, fake_cols;
static struct {
    uint32_t row, col;
    char text[256];
} calls[MAXCALLS];
static size_t ncalls;
static bool cursor_set;
static uint32_t cursor_row, cursor_col;

static void f_region_size(const struct axon_host *h, axon_region r, uint32_t *rows, uint32_t *cols) {
    (void)h;
    (void)r;
    *rows = fake_rows;
    *cols = fake_cols;
}

static void f_draw_text(const struct axon_host *h, axon_region r, uint32_t row, uint32_t col,
                        const char *utf8, size_t len, struct axon_style style) {
    (void)h;
    (void)r;
    (void)style;
    if (ncalls < MAXCALLS) {
        calls[ncalls].row = row;
        calls[ncalls].col = col;
        size_t n = len < 255 ? len : 255;
        memcpy(calls[ncalls].text, utf8, n);
        calls[ncalls].text[n] = 0;
    }
    ncalls++;
}

static void f_set_cursor(const struct axon_host *h, axon_region r, uint32_t row, uint32_t col) {
    (void)h;
    (void)r;
    cursor_set = true;
    cursor_row = row;
    cursor_col = col;
}

static const struct axon_host fake = {
    .size = sizeof(struct axon_host),
    .region_size = f_region_size,
    .draw_text = f_draw_text,
    .set_cursor = f_set_cursor,
};

static void reset_calls(void) {
    ncalls = 0;
    cursor_set = false;
}

/* ---- fixture: a registry holding a real buffer ---- */

static char dir[] = "/tmp/axon_view_XXXXXX";
static char path[256];

struct fx {
    struct registry *r;
    struct buffer *b;
    struct view *v;
    struct owner o;
};

static void fx_open(struct fx *f, const char *data, size_t len) {
    snprintf(path, sizeof path, "%s/f", dir);
    FILE *fp = fopen(path, "wb");
    if (fp) {
        fwrite(data, 1, len, fp);
        fclose(fp);
    }
    f->o = (struct owner){"axon", INT32_MIN, &fake};
    f->r = registry_new(NULL);
    f->b = buffer_open(path);
    reg_provide(f->r, &f->o, AXON_BUFFER_SERVICE, 1, 0, buffer_vtable(), f->b);
    f->v = view_new(f->r);
    reset_calls();
}

static void fx_close(struct fx *f) {
    view_free(f->v);
    buffer_free(f->b);
    registry_free(f->r);
    unlink(path);
}

TEST(view_draws_visible_only) {
    size_t n = 200000;
    char *data = malloc(n * 2);
    for (size_t i = 0; i < n; i++) {
        data[2 * i] = 'a';
        data[2 * i + 1] = '\n';
    }
    struct fx f;
    fx_open(&f, data, n * 2);
    free(data);
    fake_rows = 5;
    fake_cols = 80;
    const struct axon_view_v1 *vt = view_vtable();
    vt->set_top_line(f.v, 100);
    CHECK_INT(vt->top_line(f.v), 100);
    vt->draw(f.v, &fake, AXON_REGION_MAIN);
    CHECK_INT(ncalls, 5);
    for (size_t i = 0; i < 5 && i < ncalls; i++) {
        CHECK_INT(calls[i].row, i);
        CHECK_STR(calls[i].text, "a");
    }
    CHECK_INT(vt->height(f.v), 5);
    CHECK_INT(vt->width(f.v), 80);
    fx_close(&f);
}

TEST(view_tab_expansion) {
    struct fx f;
    fx_open(&f, "\tx\n", 3);
    fake_rows = 5;
    fake_cols = 80;
    const struct axon_view_v1 *vt = view_vtable();
    vt->set_cursor(f.v, (axon_pos){0, 1});
    vt->draw(f.v, &fake, AXON_REGION_MAIN);
    CHECK_INT(ncalls, 1);
    CHECK_STR(calls[0].text, "        x");
    CHECK(cursor_set);
    CHECK_INT(cursor_row, 0);
    CHECK_INT(cursor_col, 8);
    fx_close(&f);
}

TEST(view_tab_mid_line) {
    struct fx f;
    fx_open(&f, "ab\tc\n", 5);
    fake_rows = 5;
    fake_cols = 80;
    const struct axon_view_v1 *vt = view_vtable();
    vt->set_cursor(f.v, (axon_pos){0, 3});
    vt->draw(f.v, &fake, AXON_REGION_MAIN);
    CHECK_STR(calls[0].text, "ab      c");
    CHECK_INT(cursor_col, 8);
    fx_close(&f);
}

TEST(view_hides_trailing_cr) {
    struct fx f;
    fx_open(&f, "dos\r\nline\r\n", 11);
    fake_rows = 5;
    fake_cols = 80;
    view_vtable()->draw(f.v, &fake, AXON_REGION_MAIN);
    CHECK_INT(ncalls, 2);
    CHECK_STR(calls[0].text, "dos");
    CHECK_STR(calls[1].text, "line");
    fx_close(&f);
}

TEST(view_clips_at_width) {
    struct fx f;
    fx_open(&f, "abcdefghij\n", 11);
    fake_rows = 5;
    fake_cols = 4;
    view_vtable()->draw(f.v, &fake, AXON_REGION_MAIN);
    CHECK_INT(ncalls, 1);
    CHECK_STR(calls[0].text, "abcd");
    fx_close(&f);
}

TEST(view_cursor_offscreen_hidden) {
    struct fx f;
    fx_open(&f, "a\nb\nc\nd\ne\nf\n", 12);
    fake_rows = 2;
    fake_cols = 80;
    const struct axon_view_v1 *vt = view_vtable();
    vt->set_top_line(f.v, 3);
    vt->set_cursor(f.v, (axon_pos){1, 0});
    vt->draw(f.v, &fake, AXON_REGION_MAIN);
    CHECK(!cursor_set);
    /* below the bottom is hidden too */
    reset_calls();
    vt->set_cursor(f.v, (axon_pos){5, 0});
    vt->draw(f.v, &fake, AXON_REGION_MAIN);
    CHECK(!cursor_set);
    /* visible: screen row is relative to top */
    reset_calls();
    vt->set_cursor(f.v, (axon_pos){4, 0});
    vt->draw(f.v, &fake, AXON_REGION_MAIN);
    CHECK(cursor_set);
    CHECK_INT(cursor_row, 1);
    fx_close(&f);
}

TEST(view_set_top_clamped) {
    struct fx f;
    fx_open(&f, "a\nb\nc\n", 6);
    const struct axon_view_v1 *vt = view_vtable();
    vt->set_top_line(f.v, 1000000000);
    CHECK_INT(vt->top_line(f.v), 2);
    fx_close(&f);
}

int main(void) {
    setlocale(LC_CTYPE, "C.UTF-8");
    if (!mkdtemp(dir))
        return 1;
    RUN(view_draws_visible_only);
    RUN(view_tab_expansion);
    RUN(view_tab_mid_line);
    RUN(view_hides_trailing_cr);
    RUN(view_clips_at_width);
    RUN(view_cursor_offscreen_hidden);
    RUN(view_set_top_clamped);
    rmdir(dir);
    return TEST_EXIT();
}
