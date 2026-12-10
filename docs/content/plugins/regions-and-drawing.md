+++
title = "Regions and drawing"
description = "Claim part of the screen, draw into it each frame, and how the kernel lays regions out."
weight = 50
+++

A plugin draws only into screen regions it owns. It claims a region with a
spec and a draw function; the kernel lays out all claims, and on every frame
calls each draw function with its region.

## Claim a region

```c
typedef int32_t axon_region; /* < 0 = invalid */
typedef void (*axon_draw_fn)(const struct axon_host *h, axon_region region, void *ud);

axon_region (*claim_region)(const struct axon_host *, const struct axon_region_spec *spec, axon_draw_fn fn, void *ud);
```

```c
enum axon_region_kind { AXON_REGION_EDGE, AXON_REGION_ROW };
enum axon_edge { AXON_EDGE_TOP, AXON_EDGE_BOTTOM, AXON_EDGE_LEFT, AXON_EDGE_RIGHT };
/* `size` must be sizeof(struct axon_region_spec) as built (append-only growth);
 * claim_region rejects a smaller spec. Initialise with designated initialisers. */
struct axon_region_spec {
    uint32_t size;
    uint32_t kind;      /* enum axon_region_kind */
    uint32_t edge;      /* AXON_REGION_EDGE: enum axon_edge */
    uint32_t thickness; /* AXON_REGION_EDGE: rows (top/bottom) or cols (left/right) */
    int32_t row;        /* AXON_REGION_ROW: row < 0 counts from bottom */
};
```

There are two kinds:

- **Edge** (`AXON_REGION_EDGE`): a strip `thickness` rows high on the top or
  bottom edge, or `thickness` columns wide on the left or right edge. Edge
  regions stack and never conflict.
- **Row** (`AXON_REGION_ROW`): exactly one screen row, the full width.
  `row` counts from the top (`0` is the first row) or, when negative, from the
  bottom (`-1` is the last). Absolute rows are exclusive.

`claim_region` returns the region's handle, `1` or more, or a negative value
when `spec` is `NULL`, its `size` is smaller than the smallest spec the kernel
understands, `kind` or `edge` is out of range, or memory runs out. The kernel
copies the spec, so it can live on the stack. A region can be claimed at any
time and stays until the plugin is unloaded; there is no call to release one.

Claiming a region requests a redraw.

## The region example

`examples/region/region.c` claims a one-row strip on the top edge and writes
into it in bold. It builds next to `hello` into `build/examples/region.so`, or
out of tree with the same command as
[your first plugin](@/plugins/first-plugin.md#build-it-out-of-tree).

{{<example path="region/region.c" lang="c" />}}

Loaded with the bundled plugins on a 10-row terminal, it takes the first row,
the status line takes the last, and the file gets what is between:

```text
hello from a region
#include "axon/axon.h"

static int greet(const struct axon_host *h, const char *args
    (void)args;
    (void)ud;
    h->log(h, AXON_LOG_INFO, "hello from a plugin");
    return AXON_OK;
}
hello.c  1:1
```

If there are diagnostics, the kernel's banner covers the first row until the
first key press, region or not, unless a handler consumed the `diagnostics`
event; then the banner never appears.

## Layout

The kernel computes the layout before `startup`, again after `startup`, on
every resize, and whenever a region is claimed. In order:

1. **Absolute rows.** Each row claim gets its row if it is on screen. When
   several claim the same row, the higher priority wins, then the earlier
   claim, unless `[conflicts] row.N` names the winner (`N` as the plugin wrote
   it, so `row.-1` for the last row). The loser's region gets no space, and
   `PLUGIN row N lost to OTHER` is reported once per plugin and row; the
   losing plugin keeps running.
2. **Edge strips.** All edge claims, on all four sides, are processed in one
   order: higher priority first, then claim order. Before each strip, absolute
   rows at the top and bottom boundary of what is left are cut off. Each strip
   then takes the outermost part of what is left, across its full span. So
   with equal priority, the first claim sits nearest the edge, and a
   high-priority bottom strip spans the full width under a lower-priority
   left strip.
   - A top or bottom strip stops at the next absolute row: it gets at most
     the free rows up to that row. With a row claim at row 1, a top strip of
     thickness 3 gets one row (row 0), even if many rows remain below.
   - A left or right strip spans the full remaining height, including any
     absolute rows inside it. Those rows are drawn after the edge regions,
     across the full width, so they paint over that part of the strip.
   - A strip gets what is left if that is less than its `thickness`, and no
     space if nothing is left.
3. **Main area.** The largest band of rows still free is the main area, which
   the `view` service draws. Leftover cells outside it stay blank.

A region with no space keeps its handle; its size is 0 by 0 and its draw
function is not called until a later layout gives it space.

## Frames

The kernel draws a frame at the end of a main-loop iteration in which
something asked for one: `request_redraw`, a region claim, a resize, or the
first key press clearing the banner.

```c
void (*request_redraw)(const struct axon_host *);
```

Requests are coalesced: ten calls in one iteration give one frame. Every frame
starts from a blank screen. The kernel calls the `view` service's `draw` for
the main area, then the draw function of every edge region, then of every
absolute row, each group in claim order. It then compares the result with the
previous frame and writes only the cells that changed.

So a draw function paints its whole region every time, from state it keeps
elsewhere, and draws nothing outside the call: anything drawn between frames
is cleared before the next one. When that state changes, call
`request_redraw`.

## Drawing calls

```c
void (*region_size)(const struct axon_host *, axon_region r, uint32_t *rows, uint32_t *cols);
void (*draw_text)(const struct axon_host *, axon_region r, uint32_t row, uint32_t col, const char *utf8, size_t len, struct axon_style style);
void (*fill)(const struct axon_host *, axon_region r, uint32_t row, uint32_t col, uint32_t rows, uint32_t cols, uint32_t codepoint, struct axon_style style);
void (*set_cursor)(const struct axon_host *, axon_region r, uint32_t row, uint32_t col);
```

Coordinates are relative to the region and 0-based; `col` counts display
columns. Everything is clipped to the region, and a call on a region the
plugin does not own does nothing.

- `region_size` stores the region's current size; either pointer may be
  `NULL`. An unknown region, or one without space, is 0 by 0.
- `draw_text` writes `len` bytes of UTF-8 (no terminating NUL needed) on one
  row, from `col` rightwards. It does not wrap; text past the right edge is
  cut. A double-width character that does not fit in the last column becomes
  a space. Control characters are drawn as `?`.
- `fill` paints a `rows` by `cols` rectangle from (`row`, `col`) with one
  codepoint.
- `set_cursor` places the terminal cursor. The last call in a frame wins; if
  nothing calls it during a frame, the cursor is hidden.

### Style

```c
#define AXON_COLOR_DEFAULT 0xFFFFFFFFu /* else 0x00RRGGBB */
enum { AXON_ATTR_BOLD = 1, AXON_ATTR_ITALIC = 2, AXON_ATTR_UNDERLINE = 4, AXON_ATTR_REVERSE = 8 };
struct axon_style {
    uint32_t fg, bg;
    uint16_t attrs;
};
```

`fg` and `bg` are `AXON_COLOR_DEFAULT`, the terminal's own colour, or a
24-bit colour `0x00RRGGBB`, sent as a true-colour escape sequence. `attrs` is
any combination of `AXON_ATTR_BOLD`, `AXON_ATTR_ITALIC`,
`AXON_ATTR_UNDERLINE` and `AXON_ATTR_REVERSE`.

This plugin claims the last row and paints it teal with right-aligned text;
the [main loop](@/plugins/main-loop.md#timers) page adds the timer that
counts `ticks`:

```c
#include "axon/axon.h"

#include <stdio.h>

static unsigned ticks;

static void draw(const struct axon_host *h, axon_region r, void *ud) {
    (void)ud;
    uint32_t rows, cols;
    h->region_size(h, r, &rows, &cols);
    struct axon_style bar = {0x00FFFFFF, 0x000D7264, 0}; /* 0x00RRGGBB */
    h->fill(h, r, 0, 0, rows, cols, ' ', bar);
    char text[32];
    int n = snprintf(text, sizeof text, "%u ticks", ticks);
    if (n > 0 && (uint32_t)n <= cols)
        h->draw_text(h, r, 0, cols - (uint32_t)n, text, (size_t)n, bar);
}

static int bar_init(const struct axon_host *h, void **ctx) {
    *ctx = NULL;
    struct axon_region_spec spec = {
        .size = sizeof(struct axon_region_spec),
        .kind = AXON_REGION_ROW,
        .row = -1, /* the last row */
    };
    return h->claim_region(h, &spec, draw, NULL) < 0 ? AXON_ERR : AXON_OK;
}

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "bar",
    .version = "0.1",
    .init = bar_init,
};
```

With the bundled status line loaded too, the bar takes the last row and the
status line's bottom strip moves up one row: an absolute row at the edge of
the screen is cut off before the edge strips are placed.

## The main area

`AXON_REGION_MAIN` (`0`) is the main area. The `view` service draws it, and
only a plugin that replaced or wrapped `view` may draw into it; anyone may ask
its size with `region_size`. To change how text is shown, wrap or replace
`view`; see [services](@/plugins/services.md#wrap-a-service).
