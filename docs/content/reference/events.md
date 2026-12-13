+++
title = "Events"
description = "Every event the kernel and the bundled plugins emit, with payload types and timing."
weight = 30
+++

Handlers are registered with [`subscribe`](@/reference/host-api.md#subscribe)
and run highest priority first, then in subscription order, until one returns
`AXON_CONSUMED`. A payload belongs to the emitter and is valid only during
the handler call; copy what you keep.

```c
#define AXON_EVENT_STARTUP "startup"         /* payload NULL */
#define AXON_EVENT_SHUTDOWN "shutdown"       /* payload NULL */
#define AXON_EVENT_KEY "key"                 /* const struct axon_key_event * */
#define AXON_EVENT_RESIZE "resize"           /* const struct axon_resize_event * */
#define AXON_EVENT_DIAGNOSTICS "diagnostics" /* const struct axon_diagnostics_event * */
```

```c
#define AXON_BUFFER_EVENT_CHANGED "buffer.changed" /* const struct axon_buffer_change * */
#define AXON_CURSOR_EVENT_MOVED "cursor.moved" /* payload: const axon_pos * */
```

| Constant | Name | Payload | Emitted by |
| --- | --- | --- | --- |
| `AXON_EVENT_STARTUP` | `startup` | `NULL` | kernel |
| `AXON_EVENT_DIAGNOSTICS` | `diagnostics` | `const struct axon_diagnostics_event *` | kernel |
| `AXON_EVENT_KEY` | `key` | `const struct axon_key_event *` | kernel |
| `AXON_EVENT_RESIZE` | `resize` | `const struct axon_resize_event *` | kernel |
| `AXON_EVENT_SHUTDOWN` | `shutdown` | `NULL` | kernel |
| `AXON_BUFFER_EVENT_CHANGED` | `buffer.changed` | `const struct axon_buffer_change *` | kernel's buffer service (`include/axon/buffer.h`) |
| `AXON_CURSOR_EVENT_MOVED` | `cursor.moved` | `const axon_pos *` | cursor plugin (`plugins/cursor/cursor.h`) |

The kernel ignores what its own `emit` returns, except for `key` and
`diagnostics` below. Consuming any event still stops the handlers after
yours.

## `startup` {#startup}

Once, after every plugin's `init` and a layout of the regions claimed so far,
before the first frame. Only when axon got a terminal: if standard input is
not one, axon exits after `init` without `startup` or `shutdown`. Regions
claimed in a `startup` handler are laid out before `diagnostics`.

## `diagnostics` {#diagnostics}

```c
struct axon_diagnostics_event {
    size_t count;
    const char *const *messages;
};
```

Once, right after `startup`, and only when there are diagnostics by then.
`messages` holds `count` message strings, the texts listed in the
[diagnostics reference](@/reference/diagnostics.md). If a handler returns
`AXON_CONSUMED`, the kernel never draws its banner for the rest of the
session. Diagnostics raised later are not re-emitted; they go to the log and
the exit summary.

## `key` {#key}

For every decoded key press, in input order. The payload is a
`struct axon_key_event`; see [keys](@/reference/keys.md) for its members and
the decoding. When no handler consumes `Ctrl-C` (`AXON_KEY_CHAR`, codepoint
`'c'`, mods exactly `AXON_MOD_CTRL`), the kernel runs the command `quit`.

## `resize` {#resize}

```c
struct axon_resize_event {
    uint32_t rows, cols;
};
```

After the terminal was resized (`SIGWINCH`) and the layout recomputed.
`rows` and `cols` are the new terminal size. A frame follows.

## `shutdown` {#shutdown}

Once, after the main loop stopped, before any `deinit`. Emitted only when
`startup` was.

## `buffer.changed` {#buffer-changed}

```c
struct axon_buffer_change {
    axon_buffer_id id;
    axon_pos from, old_to, new_to;
};
```

After every successful [`replace`](@/reference/buffer-service.md#replace),
whoever called it. The text that was `[from, old_to)` is now
`[from, new_to)`; positions after `old_to` moved accordingly. The kernel
also schedules a redraw. Lines read before the edit are no longer valid.

## `cursor.moved` {#cursor-moved}

Emitted by the bundled cursor plugin through its own host, after every
[`set`](@/reference/cursor-service.md#set) and
[`move`](@/reference/cursor-service.md#move) (including the `cursor.*`
commands), and on every `startup` and `resize`, whether or not the position
changed. The payload points to the new position (line, byte column). By
then the view has scrolled to it and a redraw was requested.

## Your own events

Any plugin may emit any name; [`emit`](@/reference/host-api.md#emit) accepts
it without registration. Prefix names with the plugin's name and document the
payload type next to the constant, as `cursor.h` does. Do not emit the kernel's
names.
