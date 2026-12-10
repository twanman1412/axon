+++
title = "Config and logging"
description = "Read your plugin's config keys, write to axon.log, and report failure."
weight = 70
+++

## Config

```c
const char *(*config_get)(const struct axon_host *, const char *key); /* scoped to [plugin.<name>] */
```

`config_get` reads a key from the plugin's own section of the config file,
`[plugin.NAME]`, where `NAME` is the descriptor's `name`. It returns `NULL`
when the key is not set, or `key` is `NULL`. A plugin cannot read other
sections.

The value is plain text with surrounding whitespace trimmed: no quoting, no
escapes, no types. Parse it yourself and decide what a bad value means. The
string belongs to the kernel and stays valid until after `deinit`, so you can
keep the pointer.

The kernel itself reads `enabled` and `priority` from the same section; the
other keys are the plugin's. The file format is in
[configuration](@/using/configuration.md).

```ini
[plugin.greeter]
greeting = hi
repeat = 3
```

```c
#include "axon/axon.h"

#include <stdlib.h>
#include <string.h>

static const char *greeting = "hello";
static long repeat = 1;

static int greeter_init(const struct axon_host *h, void **ctx) {
    *ctx = NULL;
    const char *g = h->config_get(h, "greeting"); /* [plugin.greeter] greeting = ... */
    if (g)
        greeting = g; /* the kernel owns the string; it outlives deinit */
    const char *r = h->config_get(h, "repeat");
    if (r) {
        char *end;
        long v = strtol(r, &end, 10);
        if (*r == '\0' || *end != '\0' || v < 1) {
            h->log(h, AXON_LOG_ERROR, "repeat = %s is not a positive number", r);
            return AXON_ERR; /* shows up as "greeter skipped: init failed" */
        }
        repeat = v;
    }
    h->log(h, AXON_LOG_INFO, "greeting %s %ld times (%zu bytes)", greeting, repeat,
           strlen(greeting));
    return AXON_OK;
}

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "greeter",
    .version = "0.1",
    .init = greeter_init,
};
```

With the config above, this writes:

```text
2026-12-10T10:58:40 INFO [greeter] greeting hi 3 times (2 bytes)
```

## Logging

```c
enum axon_log_level { AXON_LOG_DEBUG, AXON_LOG_INFO, AXON_LOG_WARN, AXON_LOG_ERROR };

void (*log)(const struct axon_host *, int level, const char *fmt, ...) AXON_PRINTF(3, 4);
```

`log` formats like `printf` and appends one line to `axon.log`:

```text
TIMESTAMP LEVEL [NAME] message
```

`NAME` is the plugin's name; the kernel adds the timestamp, the level and the
newline. Every level is written; there is no filter. A level outside the enum
is written as `ERROR`. If the log file could not be opened, lines are dropped.
The log's location is in [diagnostics](@/using/diagnostics.md#where-diagnostics-show-up).

`AXON_PRINTF(3, 4)` lets GCC and Clang check the format string against the
arguments, so `-Wall` (with `-Werror`, an error) catches a `%d` given a
`size_t`.

Standard output and standard error are the screen while axon runs. Never
print to them: write to the log, or draw into a region.

## Reporting failure

A plugin has no call to add a [diagnostic](@/using/diagnostics.md) of its
own. To refuse to load, log the reason at `AXON_LOG_ERROR` and return
non-zero from `init`. The kernel then reports `NAME skipped: init failed`,
which points the user at the log, where your line says why. Problems after
start-up belong in the log, or on screen in a region you own.
