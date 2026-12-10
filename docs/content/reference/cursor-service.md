+++
title = "Cursor service"
description = "cursor 1.0, from the bundled cursor plugin: the text cursor position, its commands and event."
weight = 70
+++

{{<badge text="cursor 1.0" />}}

`cursor` is provided by the bundled cursor plugin, not by the kernel. Its
header is `plugins/cursor/cursor.h`; the bundled plugins build with
`-I plugins` and include `"cursor/cursor.h"`, out of tree copy the header.
Without the cursor plugin loaded, plugins that depend on `cursor` are skipped
with `PLUGIN skipped: cursor v1 missing`.

```c
#define AXON_CURSOR_SERVICE "cursor"
#define AXON_CURSOR_MAJOR 1
#define AXON_CURSOR_MINOR 0
```

```c
#define AXON_CURSOR_EVENT_MOVED "cursor.moved" /* payload: const axon_pos * */
```

The cursor plugin (name `cursor`, priority `0`) depends on `buffer` 1.0 and
`view` 1.0. It keeps one position, in the current buffer of the outermost
`buffer` layer, read at each call.

{% <callout kind="abi" title="Vtable size"> %}
`size` comes first and the struct grows append-only within major 1. Before
calling a member added in a later minor, check
`vtable->size >= offsetof(member) + sizeof(member)`.
{% </callout> %}

## The vtable

```c
struct axon_cursor_v1 {
    uint32_t size;
    axon_pos (*get)(void *self);
    void (*set)(void *self, axon_pos p);                     /* clamps like move */
    void (*move)(void *self, int64_t dlines, int64_t dchars); /* vertical first, then horizontal */
};
```

Pass `ref->self` as `self`; the cursor plugin registers `NULL` and ignores
it.

Positions are an `axon_pos`: `line` 0-based, `col` a byte offset that is
always the start of a codepoint. Horizontal movement counts codepoints, not
display columns or grapheme clusters. A trailing `'\r'` is not part of the
line.

### `size` {#size}

```c
uint32_t size;
```

`sizeof` the `struct axon_cursor_v1` version this layer fills.

### `get` {#get}

```c
axon_pos (*get)(void *self);
```

The current position. `{0, 0}` at start-up.

### `set` {#set}

```c
void (*set)(void *self, axon_pos p);                     /* clamps like move */
```

Moves to `p`, clamped: `line` to the last line; `col` to the start of the
codepoint it falls in, and to at most the start of the line's last codepoint
(`0` on an empty line). The cursor never sits past the end of a line. The
resulting column becomes the preferred column. Then it does what every change
does; see [after a change](#after-a-change).

### `move` {#move}

```c
void (*move)(void *self, int64_t dlines, int64_t dchars); /* vertical first, then horizontal */
```

Moves `dlines` lines, then `dchars` codepoints, each clamped:

1. Vertical: the line moves by `dlines`, clamped to the first and last line.
   When `dlines` is not `0`, the column becomes the preferred column, clamped
   to the new line's last codepoint.
2. Horizontal: the column moves by `dchars` codepoints, clamped to the first
   and last codepoint of the same line; it does not wrap to other lines. When
   `dchars` is not `0`, the result becomes the preferred column.

The preferred column starts at `0`. Vertical moves keep it, so moving down
through a short line returns to the earlier column on a longer one. Then
[after a change](#after-a-change).

## After a change

After `set`, `move` and the commands below, and on every `startup` and
`resize` event, the plugin:

1. scrolls the view the least needed to show the cursor's line
   (`view` `set_top_line`);
2. sets the view's text cursor (`view` `set_cursor`);
3. requests a redraw;
4. emits [`cursor.moved`](@/reference/events.md#cursor-moved) with a
   `const axon_pos *` to the position, valid during the handler call.

## Commands

| Command | Does |
| --- | --- |
| `cursor.up` | `move(-1, 0)` |
| `cursor.down` | `move(1, 0)` |
| `cursor.left` | `move(0, -1)` |
| `cursor.right` | `move(0, 1)` |

`args` is ignored; each returns `AXON_OK`. The commands call the plugin's own
implementation directly, not through the service, so a `cursor` wrapper does
not see them. The bundled motions plugin binds them to `k`, `j`, `h`, `l`.
