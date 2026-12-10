+++
title = "View service"
description = "view 1.0: the main area, its scroll position and size, the text cursor, and drawing."
weight = 60
+++

{{<badge text="view 1.0" />}}

`view` owns the main area of the screen and draws the buffer into it. The
kernel provides it before any plugin starts, from `include/axon/view.h`.
Plugins may replace or wrap it. A plugin that registers `view` (with
`provide`, `replace` or `wrap`) may draw into `AXON_REGION_MAIN`; no other
plugin can.

```c
#define AXON_VIEW_SERVICE "view"
#define AXON_VIEW_MAJOR 1
#define AXON_VIEW_MINOR 0
```

{% <callout kind="abi" title="Vtable size"> %}
`size` comes first and the struct grows append-only within major 1. Before
calling a member added in a later minor, check
`vtable->size >= offsetof(member) + sizeof(member)`. A replacement or wrapper
sets `size` to the `sizeof` of the version it fills and forwards or
implements every member of it.
{% </callout> %}

## The vtable

```c
struct axon_view_v1 {
    uint32_t size;
    size_t (*top_line)(void *self);
    void (*set_top_line)(void *self, size_t n); /* clamped to [0, line_count-1] */
    uint32_t (*height)(void *self);
    uint32_t (*width)(void *self);
    void (*set_cursor)(void *self, axon_pos pos);
    void (*draw)(void *self, const struct axon_host *h, axon_region main); /* makes drawing wrappable */
};
```

Every function takes the layer's `self` first. None of them requests a
redraw: after changing the view, call
[`request_redraw`](@/reference/host-api.md#request_redraw).

### `size` {#size}

```c
uint32_t size;
```

`sizeof` the `struct axon_view_v1` version this layer fills.

### `top_line` {#top_line}

```c
size_t (*top_line)(void *self);
```

The buffer line shown in the first row of the main area. Starts at `0`.

### `set_top_line` {#set_top_line}

```c
void (*set_top_line)(void *self, size_t n); /* clamped to [0, line_count-1] */
```

Scrolls so line `n` is the first row. `n` is clamped to the last line of the
current buffer, read through the outermost `buffer` layer at call time.

### `height` {#height}

```c
uint32_t (*height)(void *self);
```

Rows in the main area: the value from the last layout or the last `draw`.
`0` when there is no main area.

### `width` {#width}

```c
uint32_t (*width)(void *self);
```

Columns in the main area, updated like `height`.

### `set_cursor` {#set_cursor}

```c
void (*set_cursor)(void *self, axon_pos pos);
```

Sets the text cursor to `pos` (line, byte offset in that line). The kernel's
view keeps it and, in each `draw`, places the terminal cursor there when the
line is on screen and the column fits; otherwise it places none. Once set,
there is no call to clear it. The byte column is converted to a display
column the way `draw` lays the line out: tabs to the next multiple of 8,
wide characters 2 columns, per `wcwidth(3)`.

### `draw` {#draw}

```c
void (*draw)(void *self, const struct axon_host *h, axon_region main); /* makes drawing wrappable */
```

Draws the main area. Each frame the kernel calls `draw` on the outermost
`view` layer, first in the frame, with `main` set to `AXON_REGION_MAIN` and
`h` set to the host of the plugin that registered that layer. Draw through
`h`, not through your own host. A wrapper passes `h` and `main` on to
`next`, before or after drawing its own cells.

The kernel's `draw`:

- reads the size with `region_size` and updates `height` and `width`;
- draws lines from `top_line` down, one per row, through the outermost
  `buffer` layer's [`current`](@/reference/buffer-service.md#current)
  buffer;
- drops one trailing `'\r'`, expands tabs to the next multiple of 8 columns,
  and cuts each line at the width (no wrapping);
- places the terminal cursor as described under `set_cursor`.
