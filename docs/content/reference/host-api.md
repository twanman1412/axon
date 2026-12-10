+++
title = "Host API"
description = "Every member of struct axon_host: signature, return values and rules."
weight = 10
+++

`init` receives a `const struct axon_host *`. Each plugin gets its own; it
identifies the caller, so always pass the one you were given. Every function
below takes it first. The guide pages are
[services](@/plugins/services.md),
[commands and events](@/plugins/commands-and-events.md),
[regions and drawing](@/plugins/regions-and-drawing.md),
[main loop and threads](@/plugins/main-loop.md) and
[config and logging](@/plugins/config-and-logging.md).

{% <callout kind="abi" title="Size and minor"> %}
From ABI 1.0, `struct axon_host` grows append-only within a major; ABI 0.x
may still change. `size` is the struct the kernel was built with. The loader never loads a plugin built against a newer
minor than the kernel's, so every member a plugin's headers declare is
present.
{% </callout> %}

## Data members

```c
uint32_t size, abi_major, abi_minor;
void *plugin; /* kernel-owned, opaque */
```

`size` is `sizeof(struct axon_host)` as the kernel was built;
`abi_major` and `abi_minor` are the kernel's `AXON_ABI_MAJOR` and
`AXON_ABI_MINOR`. `plugin` identifies the calling plugin to the kernel; do not
read or change it.

## Threads

Only [`post`](#post) may be called from any thread. Every other function is
for the main thread: from `init`, `deinit`, or a callback the kernel made.

## Services

### `provide` {#provide}

```c
int (*provide)(const struct axon_host *, const char *name, uint32_t major, uint32_t minor, const void *vtable, void *self);
```

Registers `vtable` and `self` as the base implementation of service `name`
version `major`, at minor version `minor`.

| Returns | When |
| --- | --- |
| `AXON_OK` | Registered. |
| `AXON_ERR_UNDECLARED` | `name` is `NULL`, or (`name`, `major`) is not in the descriptor's `provides`. |
| `AXON_ERR_CONFLICT` | The service already has a base. |
| `AXON_ERR` | `vtable` is `NULL`, or out of memory. |

- The kernel stores the pointers, not a copy: `vtable` and `self` must stay
  valid while the plugin is loaded.
- `minor` is what [`get`](#get) compares `min_minor` with. The start order
  uses the minor in the descriptor; pass the same value.
- Every entry in `provides` must be registered before `init` returns, or the
  plugin is skipped with `did not provide SERVICE vN`.
- Registering `view` (by `provide`, `replace` or `wrap`) lets the plugin draw
  into `AXON_REGION_MAIN`.

### `replace` {#replace}

```c
int (*replace)(const struct axon_host *, const char *name, uint32_t major, uint32_t minor, const void *vtable, void *self);
```

Makes `vtable` and `self` the base implementation of `name` v`major`, in place
of the current base. Wrappers already on the chain stay on top. With no base
yet, the replacer becomes the base.

| Returns | When |
| --- | --- |
| `AXON_OK` | Registered. |
| `AXON_ERR_UNDECLARED` | `name` is `NULL`, or (`name`, `major`) is not in the descriptor's `replaces`. |
| `AXON_ERR_CONFLICT` | The service was already replaced. |
| `AXON_ERR` | `vtable` is `NULL`, or out of memory. |

No reference to the displaced base is returned. If the replacing plugin is
skipped, the displaced base and its minor are restored. Same pointer lifetime
and `init` rule as `provide`.

### `wrap` {#wrap}

```c
const struct axon_service_ref *(*wrap)(const struct axon_host *, const char *name, uint32_t major, const void *vtable, void *self);
```

Adds a layer in front of `name` v`major`. Returns `next`, the ref to the layer
directly below, or `NULL` when `name` is `NULL`, (`name`, `major`) is not in
the descriptor's `wraps` (the minor there is not checked), `vtable` is
`NULL`, the service has no base, or memory runs out.

- Layers are ordered by priority: higher priority is outermost; on equal
  priority the earlier `wrap` is inner.
- `next` is owned by the kernel and stays valid while the plugin is loaded.
  What it points to changes when a layer is inserted below or the base is
  replaced: read `next->vtable` and `next->self` at call time.
- The wrapper's vtable must forward to `next`, or implement, every member of
  the struct version it was built against, with `size` set to that version's
  `sizeof`. The rule is in the header comment:

```c
    /* Service vtables and minors. A vtable's first field `size` is the authority
     * on which members it has; the registered minor alone is not (a wrapper
     * built against an older minor may sit in front of a newer provider). A
     * consumer calling a member appended in a later minor must first check
     * vtable->size >= offsetof(member) + sizeof(member). A wrapper must forward
     * (to the inner ref `wrap` returns) or fill every member of the struct
     * version it was built against, and set `size` to that version's sizeof. */
```

### `get` {#get}

```c
const struct axon_service_ref *(*get)(const struct axon_host *, const char *name, uint32_t major, uint32_t min_minor);
```

Returns the outermost layer of `name` v`major`, or `NULL` when `name` is
`NULL`, the service has no base, or the minor its base registered is below
`min_minor`.

- The ref is one stable pointer per service, owned by the kernel, valid until
  after every `deinit`. Its `vtable` and `self` change as layers are added or
  the base is replaced: read them at call time.
- `get` works without a `deps` entry, but only a declared dependency
  guarantees the provider started first.
- `min_minor` is compared with the base's registered minor, not with what the
  outermost layer fills. Check `vtable->size` before calling a member appended
  in a later minor; see [versioning](@/plugins/versioning.md#calling-a-newer-member).

## Commands

### `register_command` {#register_command}

```c
int (*register_command)(const struct axon_host *, const char *name, axon_command_fn fn, void *ud);
```

Registers `fn` as command `name`, to be called with `ud`.

| Returns | When |
| --- | --- |
| `AXON_OK` | Registered, or taken over from the previous owner. |
| `AXON_ERR_CONFLICT` | The name is owned and the owner keeps it. |
| `AXON_ERR` | `name` or `fn` is `NULL`, or out of memory. |

When the name is owned already, a `[conflicts] command.NAME` entry naming
either plugin decides; otherwise the newcomer takes it only with a strictly
higher priority. Either way the diagnostic
`PLUGIN command NAME lost to OTHER` names the loser. The previous owner is not
told. Registering a name the plugin already owns follows the same rule, so
without a `[conflicts]` entry it returns `AXON_ERR_CONFLICT`. The name is
copied. The kernel registers `quit`.

### `run_command` {#run_command}

```c
int (*run_command)(const struct axon_host *, const char *name, const char *args);
```

Calls command `name` synchronously and returns what its function returned.
Returns `AXON_ERR_NOT_FOUND` when `name` is `NULL` or not registered. `args`
is passed through as is and may be `NULL`. The command's function receives
the host of the plugin that registered it and the `ud` given then.

## Events

### `subscribe` {#subscribe}

```c
int (*subscribe)(const struct axon_host *, const char *event, axon_event_fn fn, void *ud);
```

Adds `fn` as a handler of `event`, to be called with `ud`. Returns `AXON_OK`,
or `AXON_ERR` when `event` or `fn` is `NULL`, or out of memory.

Any event name is accepted; the name is copied. Handlers run highest priority
first, then in subscription order. Subscribing the same function twice runs
it twice. The kernel events are listed in [events](@/reference/events.md).

### `emit` {#emit}

```c
int (*emit)(const struct axon_host *, const char *event, const void *payload); /* returns AXON_CONSUMED / AXON_CONTINUE */
```

Calls the handlers of `event` synchronously, in order, until one returns
`AXON_CONSUMED`. Returns `AXON_CONSUMED` if one did, else `AXON_CONTINUE`,
also when `event` is `NULL`, nobody subscribed, or memory runs out. Any return
other than `AXON_CONSUMED` passes the event on.

The handler list is copied first: a handler subscribed during the emit runs
from the next emit on. `payload` is passed as is; it belongs to the emitter
and handlers may use it only during their call. Each handler receives its own
plugin's host.

## Regions and drawing

### `claim_region` {#claim_region}

```c
axon_region (*claim_region)(const struct axon_host *, const struct axon_region_spec *spec, axon_draw_fn fn, void *ud);
```

Claims a screen region laid out from `spec`, drawn each frame by `fn(host,
region, ud)`. Returns the handle, `1` or more, or `-1` when:

- `spec` is `NULL`, or `spec->size` is smaller than the ABI 0.1 spec (through
  `row`);
- `kind` is `AXON_REGION_EDGE` and `edge` is above `AXON_EDGE_RIGHT`;
- `kind` is neither `AXON_REGION_EDGE` nor `AXON_REGION_ROW`;
- memory runs out.

The spec is copied; members a smaller spec lacks are zero, members of a
larger one are ignored. `fn` may be `NULL`: the region takes its space and is
never drawn. Handles are never reused. Claiming marks the layout dirty and
requests a redraw. An edge region with `thickness` `0`, or a row off screen,
gets no space. The layout rules are in
[regions and drawing](@/plugins/regions-and-drawing.md#layout).

### `region_size` {#region_size}

```c
void (*region_size)(const struct axon_host *, axon_region r, uint32_t *rows, uint32_t *cols);
```

Stores the current size of region `r` in `*rows` and `*cols`; either pointer
may be `NULL`. Works for any region, including other plugins' and
`AXON_REGION_MAIN`. An unknown region, or one without space, is `0` by `0`.
If the layout is dirty it is recomputed first.

### `draw_text` {#draw_text}

```c
void (*draw_text)(const struct axon_host *, axon_region r, uint32_t row, uint32_t col, const char *utf8, size_t len, struct axon_style style);
```

Draws `len` bytes of UTF-8 on row `row` of region `r`, starting at display
column `col`, in `style`. No terminating NUL is needed.

- Does nothing when `utf8` is `NULL`, the plugin does not own `r` (for
  `AXON_REGION_MAIN`: has not registered `view`), `r` has no space, or `row`
  is outside it.
- No wrapping: text past the region's right edge is cut. A double-width
  character that does not fit in the last column becomes a space.
- Invalid UTF-8 draws U+FFFD. Control characters draw as `?`. Zero-width
  codepoints draw nothing.
- Only drawing during a frame is shown; each frame starts blank.

### `fill` {#fill}

```c
void (*fill)(const struct axon_host *, axon_region r, uint32_t row, uint32_t col, uint32_t rows, uint32_t cols, uint32_t codepoint, struct axon_style style);
```

Fills `rows` by `cols` cells from (`row`, `col`) of region `r` with
`codepoint` in `style`, clipped to the region. A control character fills as
`?`, a zero-width codepoint as a space. Same ownership and frame rules as
`draw_text`.

### `set_cursor` {#set_cursor}

```c
void (*set_cursor)(const struct axon_host *, axon_region r, uint32_t row, uint32_t col);
```

Places the terminal cursor at (`row`, `col`) of region `r`. Ignored when the
plugin does not own `r`, `r` has no space, or the position is outside it.
The last call during a frame wins; a frame with no call hides the cursor.

### `request_redraw` {#request_redraw}

```c
void (*request_redraw)(const struct axon_host *);
```

Asks for a frame at the end of the current main-loop iteration. Calls are
coalesced into one frame.

## Main loop

### `watch_fd` {#watch_fd}

```c
    /* events: POLLIN/POLLOUT bits. Re-watching an fd you watch updates it; an fd
     * another plugin watches gives AXON_ERR_CONFLICT. */
int (*watch_fd)(const struct axon_host *, int fd, uint32_t events, axon_fd_fn fn, void *ud);
```

Calls `fn(host, fd, revents, ud)` in every main-loop iteration in which
`poll(2)` reports `fd` ready for `events`. `revents` can also carry
`POLLHUP`, `POLLERR` and `POLLNVAL`.

| Returns | When |
| --- | --- |
| `AXON_OK` | Watching; re-watching the plugin's own fd replaces `events`, `fn` and `ud`. |
| `AXON_ERR_CONFLICT` | Another plugin watches `fd`. |
| `AXON_ERR` | `fd` is negative, `fn` is `NULL`, `fd` is standard input or the kernel's resize pipe, or out of memory. |

The kernel does not open, close or read the fd. Unwatch it before closing it.

### `unwatch_fd` {#unwatch_fd}

```c
void (*unwatch_fd)(const struct axon_host *, int fd);
```

Stops watching `fd`. Ignored if the plugin does not watch it. Safe to call
from the fd's own callback.

### `add_timer` {#add_timer}

```c
int64_t (*add_timer)(const struct axon_host *, uint32_t ms, bool repeat, axon_cb_fn fn, void *ud);
```

Calls `fn(host, ud)` once `ms` milliseconds have passed (monotonic clock),
and with `repeat` every `ms` milliseconds after that. Returns the timer id,
`1` or more, or `-1` when `fn` is `NULL` or memory runs out.

- A one-shot timer is removed before its callback runs.
- A repeating timer that falls a whole interval or more behind is
  rescheduled from now; missed ticks are not run.
- A timer added in a timer callback is checked from the next iteration on.

### `cancel_timer` {#cancel_timer}

```c
void (*cancel_timer)(const struct axon_host *, int64_t id);
```

Cancels one of the plugin's timers. Ignored for an id that is not a live
timer of this plugin, including a one-shot timer that has fired. Safe to call
from the timer's own callback.

### `post` {#post}

```c
int (*post)(const struct axon_host *, axon_cb_fn fn, void *ud); /* the only thread-safe function */
```

Queues `fn(host, ud)` to run on the main thread and wakes the main loop.
Returns `AXON_OK`, or `AXON_ERR` when `fn` is `NULL` or memory runs out.

- Callable from any thread; the only host function that is.
- Posted callbacks run first in, first out, after the iteration's fd and
  timer callbacks and before its frame. A callback posted while the queue
  runs waits for the next iteration.
- A callback is dropped if its plugin was skipped, and never runs if the
  main loop has stopped.
- The host must outlive the call: stop and join threads in `deinit`.

## Misc

### `log` {#log}

```c
void (*log)(const struct axon_host *, int level, const char *fmt, ...) AXON_PRINTF(3, 4);
```

Formats `fmt` like `printf` and appends one line to `axon.log`:
`TIMESTAMP LEVEL [NAME] message`, where `NAME` is the plugin's name. The line
is flushed at once. Every level is written; a `level` outside
`enum axon_log_level` is written as `ERROR`. When the log file could not be
opened, the line is dropped. `AXON_PRINTF(3, 4)` lets GCC and Clang check the
format.

### `config_get` {#config_get}

```c
const char *(*config_get)(const struct axon_host *, const char *key); /* scoped to [plugin.<name>] */
```

Returns the value of `key` in the plugin's config section `[plugin.NAME]`, or
`NULL` when `key` is `NULL` or not set. The value has surrounding whitespace
trimmed and is otherwise raw text; when a key is set twice, the last value
wins. The string belongs to the kernel and stays valid until after `deinit`.
The kernel itself reads `enabled` and `priority` from the same section.
