+++
title = "Commands and events"
description = "Register and run named commands; subscribe to, consume and emit events."
weight = 40
+++

Commands and events are how plugins talk without knowing each other.
A command is a named action that something asks for: a key binding, another
plugin, later a command line. An event is something that happened, announced
to whoever listens.

## Commands

```c
typedef int (*axon_command_fn)(const struct axon_host *h, const char *args, void *ud);

int (*register_command)(const struct axon_host *, const char *name, axon_command_fn fn, void *ud);
int (*run_command)(const struct axon_host *, const char *name, const char *args);
```

Names are dotted, and by convention start with the plugin's name:
`cursor.down`, `hello.greet`. The kernel registers one command itself,
`quit`.

`register_command` returns:

| Returns | When |
| --- | --- |
| `AXON_OK` | The plugin owns the name now. |
| `AXON_ERR_CONFLICT` | The name is owned already, by another plugin or by this one re-registering it, and the owner keeps it. |
| `AXON_ERR` | `name` or `fn` is `NULL`, or out of memory. |

When two plugins register the same name, the higher priority owns it, or the
plugin named by `[conflicts] command.NAME`; on equal priority the first
registration keeps it. Either way a diagnostic `PLUGIN command NAME lost to
OTHER` names the loser. If the newcomer wins, the earlier owner is not told:
its registration just stops being called.

`run_command` calls the command's function and returns what it returned, or
`AXON_ERR_NOT_FOUND` when no plugin registered the name. `args` is passed
through as is and may be `NULL`; parsing it is up to the command. The
command's function receives the host of the plugin that registered it, not of
the caller, and the `ud` given at registration.

Commands are registered at any time, not only in `init`, and stay until the
plugin is unloaded.

## Events

```c
typedef int (*axon_event_fn)(const struct axon_host *h, const char *event, const void *payload, void *ud);

int (*subscribe)(const struct axon_host *, const char *event, axon_event_fn fn, void *ud);
int (*emit)(const struct axon_host *, const char *event, const void *payload); /* returns AXON_CONSUMED / AXON_CONTINUE */
```

`subscribe` returns `AXON_OK`, or `AXON_ERR` when `event` or `fn` is `NULL`
or memory runs out. Handlers run in priority order, highest first; on equal
priority in subscription order. Each returns `AXON_CONTINUE` to pass the event
on or `AXON_CONSUMED` to stop it there. `emit` returns `AXON_CONSUMED` if a
handler consumed the event, else `AXON_CONTINUE`.

`emit` takes a snapshot of the handlers, so a handler subscribed while an
event is being delivered first runs on the next `emit` of that event. The
payload belongs to the emitter: it is valid only during the handler call.
Copy what you need to keep.

### Kernel events

| Event | Constant | Payload | When |
| --- | --- | --- | --- |
| `startup` | `AXON_EVENT_STARTUP` | `NULL` | Once, after every plugin's `init` and the first layout, before the first frame. |
| `diagnostics` | `AXON_EVENT_DIAGNOSTICS` | `const struct axon_diagnostics_event *` | Once, after `startup`, only if there are diagnostics. |
| `key` | `AXON_EVENT_KEY` | `const struct axon_key_event *` | For every decoded key press. |
| `resize` | `AXON_EVENT_RESIZE` | `const struct axon_resize_event *` | After the terminal was resized and the layout recomputed. |
| `shutdown` | `AXON_EVENT_SHUTDOWN` | `NULL` | Once, when the main loop has stopped, before any `deinit`. Not sent if axon never got a terminal. |

- `diagnostics` carries `count` and `messages`, the same texts the banner
  and `axon.log` show. A handler that consumes it takes over: the kernel then
  never draws its banner.
- `key` carries `code` (`enum axon_key_code`), `codepoint` (for
  `AXON_KEY_CHAR`) and `mods` (`AXON_MOD_SHIFT`, `AXON_MOD_ALT`,
  `AXON_MOD_CTRL`). `Ctrl` with a letter arrives as `AXON_KEY_CHAR` with the
  lowercase letter and `AXON_MOD_CTRL`, except where the terminal sends the
  same byte as another key: `Ctrl-H` arrives as `AXON_KEY_BACKSPACE`,
  `Ctrl-I` as `AXON_KEY_TAB`, and `Ctrl-J` and `Ctrl-M` as `AXON_KEY_ENTER`,
  all with no mods. If no handler consumes `Ctrl-C`, the
  kernel runs `quit`; a plugin that consumes it takes that away. The
  [keys reference](@/reference/keys.md) has the full decoding.
- `resize` carries the new `rows` and `cols` of the terminal.

The bundled cursor plugin emits `cursor.moved`
(`AXON_CURSOR_EVENT_MOVED` in `cursor.h`) after every `set` and `move`
(including the `cursor.*` commands) and on every `startup` and `resize`,
whether or not the position changed, with a `const axon_pos *` to the new
position. See [`cursor.moved`](@/reference/events.md#cursor-moved).

### Bind a key to a command

The bundled motions plugin is nothing but a `key` handler that runs
commands. This plugin binds `g` to `hello.greet` from
[your first plugin](@/plugins/first-plugin.md):

```c
#include "axon/axon.h"

static int on_key(const struct axon_host *h, const char *event, const void *payload, void *ud) {
    (void)event;
    (void)ud;
    const struct axon_key_event *k = payload;
    if (k->code != AXON_KEY_CHAR || k->codepoint != 'g' || k->mods != 0)
        return AXON_CONTINUE; /* not ours: let the next handler see it */
    if (h->run_command(h, "hello.greet", NULL) == AXON_ERR_NOT_FOUND)
        h->log(h, AXON_LOG_WARN, "hello.greet is not registered");
    return AXON_CONSUMED;
}

static int greetkey_init(const struct axon_host *h, void **ctx) {
    *ctx = NULL;
    return h->subscribe(h, AXON_EVENT_KEY, on_key, NULL);
}

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "greetkey",
    .version = "0.1",
    .init = greetkey_init,
};
```

It does not declare a dependency on `hello`: commands are looked up when they
run, so the binding works whenever some plugin has registered the name.

### Your own events

Any plugin can emit any event name. Name yours after the plugin, and document
the payload type next to the name in your header, as `cursor.h` does:

```c
#include "axon/axon.h"

#define WORDS_EVENT_COUNTED "words.counted" /* payload: const size_t * */

static int on_counted(const struct axon_host *h, const char *event, const void *payload, void *ud) {
    (void)event;
    (void)ud;
    const size_t *n = payload; /* valid only during this call */
    h->log(h, AXON_LOG_INFO, "%zu words", *n);
    return AXON_CONTINUE;
}

static int count_cmd(const struct axon_host *h, const char *args, void *ud) {
    (void)args;
    (void)ud;
    size_t n = 42;
    h->emit(h, WORDS_EVENT_COUNTED, &n);
    return AXON_OK;
}

static int words_init(const struct axon_host *h, void **ctx) {
    *ctx = NULL;
    if (h->subscribe(h, WORDS_EVENT_COUNTED, on_counted, NULL) != AXON_OK)
        return AXON_ERR;
    return h->register_command(h, "words.count", count_cmd, NULL);
}

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "words",
    .version = "0.1",
    .init = words_init,
};
```

Do not emit the kernel's event names; their subscribers expect them from the
kernel, with the payloads above.
