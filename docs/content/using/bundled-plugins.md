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
| `motions` | `cursor`, `mode` | `h` `j` `k` `l`, `i`, `q` and `Ctrl-S` in normal mode. |
| `statusline` | `cursor`, `buffer` | A status line on the bottom edge, with the mode when `mode` is loaded. |
| `mode` | — | Editing modes and the `mode` service. |
| `insert` | `mode`, `buffer`, `cursor` | Typing in insert mode; `Esc` returns to normal. |

`motions` and `statusline` need `cursor`. Without it they are skipped with
a `cursor v1 missing` [diagnostic](@/using/diagnostics.md). `motions` and
`insert` need `mode` in the same way, and `insert` needs `cursor` too.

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

Turns normal-mode keys into commands. It subscribes to `mode.normal.key` and
handles plain keys, with no modifiers:

| Key | Command |
| --- | --- |
| `h` | `cursor.left` |
| `j` | `cursor.down` |
| `k` | `cursor.up` |
| `l` | `cursor.right` |
| `i` | `mode.set insert` |
| `q` | `quit` |
| `Ctrl-S` | `buffer.save` |

A handled key is consumed. Every other key, and any other key with `Ctrl`,
`Alt` or `Shift`, passes through. `q` quits without asking, even with unsaved
changes. `Ctrl-C` is not bound here; the kernel quits on it
when nothing consumed it.

## statusline

Claims a one-row region on the bottom edge and draws it in reverse video:

```text
MODE  NAME  LINE:COL
```

`MODE` is the current [mode](#mode) in capitals, such as `NORMAL`. It is left
out, with its separator, when the `mode` plugin is not loaded; `mode` is
looked up when drawing, not declared as a dependency.

`NAME` is the file name without its directory, or `[No Name]` when axon was
started without a file. `LINE` and `COL` start at 1 and follow the cursor;
`COL` counts characters, not bytes. The line is redrawn on `cursor.moved` and
on `resize`, and on `mode.changed`.

## mode

Holds the current editing mode and routes keys to it. A mode is only a name:
1 to 31 bytes of `a`–`z`, `0`–`9`, `_` and `-`. What a mode does belongs to
the plugins that handle its keys.

- Subscribes to `key` and re-emits each key as `mode.<current>.key` with the
  same `const struct axon_key_event *` payload. The result of that emit is the
  result for `key`: a key no mode handler consumes passes on to
  lower-priority `key` handlers, and then to the kernel's `Ctrl-C` fallback.
  Several plugins can handle one mode; they run in priority order, as for any
  event.
- Provides the service `mode`, version 1.0 (`struct axon_mode_v1` in
  `plugins/mode/mode.h`): `current` and `set`. `set` refuses an invalid name
  with `AXON_ERR` and does nothing when the name is already current.
- Registers the command `mode.set`, which takes a mode name as its argument.
- Emits `mode.changed` after the mode changes, with the new name
  (`const char *`) as payload.
- Starts in `normal`. Set `initial` in `[plugin.mode]` to start in another
  mode. An invalid value logs a warning and falls back to `normal`.

```c
h->subscribe(h, AXON_MODE_KEY_EVENT("insert"), on_insert_key, NULL);
```

## insert

Handles `mode.insert.key` and edits the current buffer at the cursor through
[`replace`](@/reference/buffer-service.md#replace), so a `buffer` wrapper sees
every edit. The cursor moves with the text by itself.

| Key | Does |
| --- | --- |
| A character (with or without `Shift`) | Inserts it. |
| `Tab` | Inserts a tab. |
| `Enter` | Splits the line, with `"\r\n"` when the line ends in `'\r'`. |
| `Backspace` | Deletes the character before the cursor; at a line start, joins with the line above. |
| `Delete` | Deletes the character under the cursor; at a line end, joins with the line below. |
| `Esc` | `mode.set normal`. |

Keys with `Ctrl` or `Alt`, and other special keys, pass through, so `Ctrl-C`
still quits. While insert is the mode, the plugin lets the cursor sit after a
line's last character ([`set_past_end`](@/reference/cursor-service.md#set_past_end));
on leaving it, the cursor steps back one character, onto the last one typed.

## Replacing one

- `cursor` is replaced through its service. Write a plugin that provides
  `cursor` and use [a priority or a `service.cursor` entry](@/using/configuration.md)
  to choose it.
- `statusline` claims an edge region, and edge regions never conflict: a
  second status line plugin would stack next to it. To replace it, set
  `enabled = false` in `[plugin.statusline]` and load the other plugin.
- `motions` and `insert` provide no service. Disable it the same way and load your own key
  handler.
