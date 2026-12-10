+++
title = "Plugins"
description = "Write a plugin against the axon C ABI."
weight = 30
sort_by = "weight"
+++

A plugin is a shared object that exports one symbol, `axon_plugin`: a
descriptor saying who it is, what it needs and what it offers. The kernel
opens every `*.so` in its plugin directory, reads the descriptor, orders the
plugins and calls each one's `init` with a host table. Everything a plugin
does after that goes through the host: there are no kernel symbols to link
against.

This is the smallest plugin axon will load. It has no `init` and does
nothing, but it builds and loads without a diagnostic:

```c
#include "axon/axon.h"

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "minimal",
    .version = "0.1",
};
```

## The headers

| Header | Declares |
| --- | --- |
| `include/axon/axon.h` | The descriptor, the host table, keys, events, regions and drawing. |
| `include/axon/buffer.h` | The kernel's `buffer` service, version 1.0. |
| `include/axon/view.h` | The kernel's `view` service, version 1.0. |
| `plugins/cursor/cursor.h` | The `cursor` service of the bundled cursor plugin, version 1.0. |

The headers are plain C with `extern "C"` guards and depend only on
`<stdbool.h>`, `<stddef.h>` and `<stdint.h>`. Copy them next to your plugin or
point `-I` at the repository.

## What the host offers

| Area | Host functions | Page |
| --- | --- | --- |
| Services | `provide`, `replace`, `wrap`, `get` | [Services](@/plugins/services.md) |
| Commands | `register_command`, `run_command` | [Commands and events](@/plugins/commands-and-events.md) |
| Events | `subscribe`, `emit` | [Commands and events](@/plugins/commands-and-events.md) |
| Screen | `claim_region`, `region_size`, `draw_text`, `fill`, `set_cursor`, `request_redraw` | [Regions and drawing](@/plugins/regions-and-drawing.md) |
| Main loop | `watch_fd`, `unwatch_fd`, `add_timer`, `cancel_timer`, `post` | [Main loop and threads](@/plugins/main-loop.md) |
| Misc | `log`, `config_get` | [Config and logging](@/plugins/config-and-logging.md) |

Start with [your first plugin](@/plugins/first-plugin.md).
