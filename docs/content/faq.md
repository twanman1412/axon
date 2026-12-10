+++
title = "FAQ"
description = "Short answers to common questions about axon and its plugins."
weight = 60
+++

## Why not a scripting language?

Scripting is not planned for this milestone. Plugins are native shared
objects that call each other through typed C function tables. A plugin runs
in-process and can do anything a shared object can, so nothing stops a plugin
from embedding an interpreter; axon does not ship one.

A related choice: a dynamic, by-name call layer for the plugin API was
considered and rejected. It adds a string lookup and argument packing to every
call, including hot paths like drawing and cursor movement, turns type errors
into runtime errors, and makes versioning vague. See
[why not dynamic calls](@/architecture.md#why-not-dynamic-calls).

## Can I write plugins in Rust or Zig?

In principle, yes. Any language that can produce a shared object exporting a
C data symbol and use C struct layouts and the C calling convention can
implement the descriptor: export `axon_plugin` as a
`const struct axon_plugin_desc` and fill in the function pointers.

Only C and C++ are shown in these docs and tested; the test suite builds a C++
plugin. Whatever the language, don't let a panic or exception unwind into
the kernel, which is C. See [C++ plugins](@/plugins/cpp.md) for the rules at
the boundary.

## Why does Ctrl-C quit?

So that axon can always be exited, even with no plugins loaded. The terminal
is in raw mode, so `Ctrl-C` reaches axon as a key event, not as `SIGINT`. The
kernel emits the `key` event first; if no plugin consumed it, the kernel runs
the `quit` command. A plugin that wants `Ctrl-C` for something else consumes
the key. See [quitting](@/using/command-line.md#quitting).

## What happens when two plugins conflict?

The higher priority wins, unless the `[conflicts]` section of the config
names the winner.

- **Services**: the loser is skipped before it starts. Dependencies name
  services, not plugins, so a plugin that needs the service is skipped only
  if no plugin is left to provide it. If several plugins tie for the highest
  priority, all of them are skipped with a `tie with` message.
- **Commands**: the winner owns the name. A loser that registers after the
  winner gets `AXON_ERR_CONFLICT` from `register_command`; one that registered
  first loses the name when the winner registers. On a tie the plugin that
  registered first keeps it. The loser keeps running.
- **Absolute screen rows**: the winner gets the row and the loser's region is
  empty. On a tie the earlier claim wins. The loser keeps running.

Edge strips, such as a status line on the bottom edge, never conflict; they
stack. Every conflict is a [diagnostic](@/using/diagnostics.md). See
[conflicts](@/using/configuration.md#conflicts).

## Is the ABI stable?

Not yet. axon is at ABI 0.1.

{% <callout kind="abi" title="ABI stability"> %}
ABI 0.x may change before 1.0; from 1.0 append-only within a major, breaking changes need a new major.
{% </callout> %}

A plugin built for a different major, or for a newer minor than the kernel's,
is skipped with a diagnostic. See [versioning](@/plugins/versioning.md).

## Why C23?

axon was a C23 project before the plugin system existed, and the kernel was
written in the same language. What plugins depend on is the ABI, and that is
plain C: structs, function pointers and fixed-width integers, with
`extern "C"` guards in the headers. The test suite compiles the public headers
as C++20 and loads a C++ plugin.

## Where are the logs?

In `~/.local/state/axon/axon.log`, or `$XDG_STATE_HOME/axon/axon.log` when
`XDG_STATE_HOME` is set and not empty. axon appends to it and creates the
directories. Plugins write to it with `host->log`, and every diagnostic is
logged there too. See [files and directories](@/using/command-line.md#files-and-directories)
and [logging](@/plugins/config-and-logging.md#logging).

## How do I disable a plugin?

Set `enabled = false` in its section of the config file,
`$XDG_CONFIG_HOME/axon/config` (default `~/.config/axon/config`):

```ini
[plugin.statusline]
enabled = false
```

A disabled plugin is skipped without a diagnostic. Its file is still opened,
so its constructors still run; to keep a library from being loaded at all,
move it out of the plugin directory. See
[plugin sections](@/using/configuration.md#plugin-sections).

## Can a plugin crash axon?

Yes. A plugin is a shared object running inside the axon process, with no
isolation. A crash in a plugin crashes axon.

The terminal survives it: on `SIGSEGV`, `SIGABRT`, `SIGBUS`, `SIGFPE` and the
other fatal signals the kernel restores the terminal settings, leaves the
alternate screen and shows the cursor, then re-raises the signal. The handler
runs on an alternate signal stack, so a stack overflow is covered. See
[crash safety](@/architecture.md#crash-safety).

A plugin that fails without crashing, for example by returning an error from
`init`, is skipped and reported; axon still starts.

## Why is the buffer read-only?

Because the edit API is designed against a real use, not published untested.
Once the ABI reaches 1.0 an API can only grow, so an edit API that turns out
wrong would be stuck. The `buffer` service v1 has `current`, `path`,
`line_count` and `line`; insert, delete and save are planned for 0.2. See the
[roadmap](@/roadmap.md) and the [buffer service](@/reference/buffer-service.md).

## Can plugins be reloaded without restarting?

No. Plugins are discovered and started once, at startup, and the config is
read once. Restart axon to pick up a changed plugin or config.

## Does axon run on macOS or Windows?

axon does not build on macOS today: `src/loop.c` and `src/tty.c` call
`pipe2`, which macOS lacks. Linux is what is built and tested. Windows is not
supported.

## How do I contribute?

The code is at [github.com/twanman1412/axon](https://github.com/twanman1412/axon).
There is no written contribution process yet. To build and run the tests:

```sh
cmake -B build && cmake --build build
ctest --test-dir build --output-on-failure
```
