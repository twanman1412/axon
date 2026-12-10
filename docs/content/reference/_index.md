+++
title = "Reference"
description = "The axon C ABI, member by member: the host table, types, events, keys, the services and every diagnostic."
weight = 40
sort_by = "weight"
+++

{{<badge text="ABI v0.1" />}}

The C ABI as of `AXON_ABI_MAJOR` 0, `AXON_ABI_MINOR` 1. Every signature on
these pages is copied from the headers; the behaviour described is the
kernel's at the same revision. For how to use it, read the
[plugin guide](@/plugins/_index.md).

{% <callout kind="abi" title="ABI stability"> %}
ABI 0.x may change before 1.0; from 1.0 append-only within a major, breaking changes need a new major.
{% </callout> %}

| Page | Covers | Header |
| --- | --- | --- |
| [Host API](@/reference/host-api.md) | Every function in `struct axon_host`. | `include/axon/axon.h` |
| [Types](@/reference/types.md) | The descriptor, results, service declarations, regions, styles, callbacks and macros. | `include/axon/axon.h` |
| [Events](@/reference/events.md) | Every kernel event and `cursor.moved`, with payloads. | `include/axon/axon.h`, `plugins/cursor/cursor.h` |
| [Keys](@/reference/keys.md) | Key codes, modifiers, and how terminal input decodes to them. | `include/axon/axon.h` |
| [Buffer service](@/reference/buffer-service.md) | `buffer` 1.0, provided by the kernel. | `include/axon/buffer.h` |
| [View service](@/reference/view-service.md) | `view` 1.0, provided by the kernel. | `include/axon/view.h` |
| [Cursor service](@/reference/cursor-service.md) | `cursor` 1.0, provided by the bundled cursor plugin. | `plugins/cursor/cursor.h` |
| [Diagnostics](@/reference/diagnostics.md) | Every diagnostic message, the banner and the exit summary. | `src/` |

## Conventions

- **Main thread.** All plugin code runs on one thread. Every host function
  except [`post`](@/reference/host-api.md#post) must be called on it: from
  `init`, `deinit` or a callback the kernel made.
- **Your host.** Each plugin gets its own `const struct axon_host *`. Pass it
  as the first argument of every host call; every callback the kernel makes
  for the plugin receives it. It stays valid until after `deinit`.
- **Results.** Functions returning `int` return a value of `enum axon_result`
  (`AXON_OK` is `0`, errors are negative), except where an entry says
  otherwise.
- **Strings.** String arguments are read during the call. Names the kernel
  keeps (service, command and event names) are copied.
- **Lifetime.** Services, commands, subscriptions and regions stay until the
  plugin is unloaded; there are no calls to remove them. Fd watches and timers
  stay until `unwatch_fd` or `cancel_timer` (or a one-shot timer fires). A
  plugin skipped after `init` has all of it removed.
