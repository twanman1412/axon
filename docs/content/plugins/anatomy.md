+++
title = "Anatomy of a plugin"
description = "The descriptor, its fields, and the lifecycle from dlopen to deinit."
weight = 20
+++

## The descriptor

Every plugin exports `axon_plugin`, a `const struct axon_plugin_desc`.
Define it with `AXON_PLUGIN`, which adds the export attribute (and, in C++,
the C linkage; see [C++ plugins](@/plugins/cpp.md)).

```c
struct axon_plugin_desc {
    uint32_t size;
    uint32_t abi_major, abi_minor;
    const char *name, *version;
    int32_t priority;
    const struct axon_service_decl *deps; /* minor = minimum minor */
    const struct axon_service_decl *provides, *replaces, *wraps;
    int (*init)(const struct axon_host *host, void **ctx);
    void (*deinit)(void *ctx);
};
```

| Field | Set it to | Notes |
| --- | --- | --- |
| `size` | `sizeof(struct axon_plugin_desc)` | The struct may grow append-only. A descriptor smaller than the smallest the kernel knows is skipped with `bad descriptor size`. |
| `abi_major`, `abi_minor` | `AXON_ABI_MAJOR`, `AXON_ABI_MINOR` | The ABI the plugin was built against. See [versioning](@/plugins/versioning.md). |
| `name` | a unique name | Names the config section `[plugin.NAME]`, the plugin's log lines and its diagnostics. A second plugin with the same name is skipped. |
| `version` | the plugin's version | Free text. The kernel does not read it. |
| `priority` | usually `0` | See [priority](#priority). `[plugin.NAME] priority` in the config replaces it. |
| `deps` | services the plugin uses | Each entry's `minor` is the minimum minor it needs. |
| `provides` | services `init` will `provide` | See [services](@/plugins/services.md). |
| `replaces` | services `init` will `replace` | |
| `wraps` | services `init` will `wrap` | |
| `init` | your start-up function | May be `NULL`. Returns `0` on success. |
| `deinit` | your clean-up function | May be `NULL`. Gets the `ctx` that `init` stored. |

The four service lists are arrays of `struct axon_service_decl` (`name`,
`major`, `minor`) that end with a `{0}` entry. A `NULL` list is an empty one.

```c
#include "axon/axon.h"
#include "axon/buffer.h"

#include <stdlib.h>

struct state {
    const struct axon_service_ref *buffer;
    unsigned greets;
};

static int counter_init(const struct axon_host *h, void **ctx) {
    struct state *s = calloc(1, sizeof *s);
    if (!s)
        return AXON_ERR;
    s->buffer = h->get(h, AXON_BUFFER_SERVICE, AXON_BUFFER_MAJOR, AXON_BUFFER_MINOR);
    if (!s->buffer) {
        free(s); /* deinit is not called when init fails */
        return AXON_ERR;
    }
    *ctx = s;
    return AXON_OK;
}

static void counter_deinit(void *ctx) {
    free(ctx);
}

static const struct axon_service_decl deps[] = {
    {AXON_BUFFER_SERVICE, AXON_BUFFER_MAJOR, AXON_BUFFER_MINOR},
    {0},
};

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "counter",
    .version = "0.1",
    .priority = 0,
    .deps = deps,
    .init = counter_init,
    .deinit = counter_deinit,
};
```

### Why the service lists are static

Providing, replacing and wrapping are declared in the descriptor, not only
done in `init`. So the kernel knows the whole service graph, and every service
conflict, before it runs any plugin code. It settles conflicts and missing
dependencies up front and skips the losers without ever starting them.

The declarations are binding both ways. `provide`, `replace` or `wrap` for a
service the plugin did not declare fails (`AXON_ERR_UNDECLARED`, or `NULL`
from `wrap`). Returning from `init` without registering a declared service
skips the plugin with `did not provide SERVICE vN`.

Commands, event subscriptions and regions are not declared. Conflicts over
command names and screen rows are settled at runtime, and the plugin that
loses keeps running.

## Lifecycle

1. **Discover.** The kernel lists the files ending in `.so` in the plugin
   directory and opens them in name order with `dlopen(RTLD_NOW | RTLD_LOCAL)`:
   every undefined symbol must resolve at load time, and plugins never see
   each other's symbols. Opening a library runs its constructors (in C++, its
   static initialisers), even when the plugin is then disabled or skipped.
2. **Check.** The file must export `axon_plugin`, the descriptor's `size` and
   ABI version must be acceptable, the plugin must not be disabled with
   `[plugin.NAME] enabled = false`, and its name must be new.
3. **Resolve.** Service conflicts are settled by priority or `[conflicts]`;
   plugins that tie for the highest priority with no `[conflicts]` entry
   are all skipped.
   A plugin whose dependency or wrapped service nobody left offers is skipped,
   and so are the plugins that needed it.
4. **Order.** A plugin starts after the plugins that offer what it depends
   on or wraps, and a replacer after the plain provider of what it replaces.
   Among plugins that are ready, lower priority starts first, then name order.
5. **Init.** `init(host, &ctx)` runs for each plugin in that order. A non-zero
   return skips the plugin with `init failed`; whatever it registered, claimed,
   watched or scheduled is removed, and `deinit` is not called, so free what
   you allocated before returning the error. A plugin that returns `0` but
   did not register a declared service is skipped too; its `deinit` does run.
   A plugin whose provider was skipped during init is skipped with
   `SERVICE vN missing` before its own `init` runs.
6. **Run.** The kernel lays out the screen, emits `startup`, then
   `diagnostics` if there are any, draws the first frame and enters the main
   loop.
7. **Exit.** The kernel emits `shutdown`, calls `deinit(ctx)` for every
   started plugin in reverse start order, then closes the libraries.

If standard input is not a terminal, axon still runs `init`, then exits with
status 1 without `startup` or `shutdown`; `deinit` still runs.

Every skip in steps 1 to 5 becomes a [diagnostic](@/using/diagnostics.md),
except a plugin disabled in the config, which is skipped silently.

## The host

`init` receives a `const struct axon_host *`, a table of function pointers.
Each plugin gets its own host, which is how the kernel knows who is calling;
pass the one you were given as the first argument of every call. Every
callback the kernel makes for your plugin (commands, events, drawing, fds,
timers, posts) receives that same host.

The host stays valid until the kernel unloads the plugin, after `deinit`, so
keeping it in a static is fine. The bundled cursor plugin does that, because
service functions get only `self`, not a host.

`ctx` is yours: the kernel stores what `init` wrote to `*ctx` and passes it to
`deinit`, nothing else.

## Priority

Priority is a signed 32-bit integer; the bundled plugins use `0`. One rule
covers every use: a higher priority is closer to the user and has the final
say.

| Where | Higher priority |
| --- | --- |
| Service conflicts | wins; the loser is skipped. On a tie for the highest priority, every tied plugin is skipped. |
| Command names | keeps the name |
| Absolute screen rows | gets the row |
| Event handlers | runs first, and may consume the event |
| Service wrappers | wraps outermost |
| Edge regions | sits nearest the edge |
| Start order (among ready plugins) | starts later |

Start order does not decide any of the other rows: wrappers, command
names, rows and event handlers are placed by priority whenever they are
registered, and registration order only breaks ties. The config file can override any plugin's priority; see
[configuration](@/using/configuration.md).
