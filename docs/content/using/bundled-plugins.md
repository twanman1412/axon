+++
title = "Bundled plugins"
description = "What cursor, motions and statusline add, and what they register."
weight = 30
+++

The kernel on its own shows the file and loads plugins. Three plugins in the
repository's `plugins/` directory turn it into something you can move around
in. They build to `build/plugins/cursor.so`, `motions.so` and `statusline.so`.
Each is an ordinary plugin: you can disable or replace any of them.

| Plugin | Needs | Adds |
| --- | --- | --- |
| `cursor` | `buffer`, `view` | The cursor and the `cursor` service. |
| `motions` | `cursor` | `h` `j` `k` `l` and `q`. |
| `statusline` | `cursor`, `buffer` | A status line on the bottom edge. |

`motions` and `statusline` need `cursor`. Without it they are skipped with
a `cursor v1 missing` [diagnostic](@/using/diagnostics.md).

## cursor

Holds the cursor position, keeps it inside the buffer, scrolls the view so it
stays visible and places the terminal cursor. It has no key bindings.

- Provides the service `cursor`, version 1.0 (`struct axon_cursor_v1` in
  `plugins/cursor/cursor.h`): `get`, `set` and `move`. `move` goes vertically
  first, then horizontally. `set` clamps like `move`.
- Registers the commands `cursor.up`, `cursor.down`, `cursor.left` and
  `cursor.right`. Each moves one line or one character and takes no arguments.
- Emits `cursor.moved` after every `set` and `move` (including the `cursor.*`
  commands) and on every `startup` and `resize`, whether or not the position
  changed, with a pointer to the new `axon_pos` as payload. Other plugins
  subscribe to it.
- Subscribes to `startup` and `resize` to re-apply the cursor to the view.

## motions

Turns keys into commands. It subscribes to the `key` event and handles plain
keys, with no modifiers:

| Key | Command |
| --- | --- |
| `h` | `cursor.left` |
| `j` | `cursor.down` |
| `k` | `cursor.up` |
| `l` | `cursor.right` |
| `q` | `quit` |

A handled key is consumed. Every other key, and any key with `Ctrl`, `Alt` or
`Shift`, passes through. `Ctrl-C` is not bound here; the kernel quits on it
when nothing consumed it.

## statusline

Claims a one-row region on the bottom edge and draws it in reverse video:

```text
NAME  LINE:COL
```

`NAME` is the file name without its directory, or `[No Name]` when axon was
started without a file. `LINE` and `COL` start at 1 and follow the cursor;
`COL` counts characters, not bytes. The line is redrawn on `cursor.moved` and
on `resize`.

## Replacing one

- `cursor` is replaced through its service. Write a plugin that provides
  `cursor` and use [a priority or a `service.cursor` entry](@/using/configuration.md)
  to choose it.
- `statusline` claims an edge region, and edge regions never conflict: a
  second status line plugin would stack next to it. To replace it, set
  `enabled = false` in `[plugin.statusline]` and load the other plugin.
- `motions` provides no service. Disable it the same way and load your own key
  handler.
