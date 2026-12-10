+++
title = "Architecture"
description = "How the kernel is put together, and why: plugins, services, static manifests, priority, regions, the main loop and crash safety."
weight = 50
+++

This page explains the shape of axon and the reasons behind it. The
[plugin guide](@/plugins/_index.md) and the [reference](@/reference/_index.md)
have the details; this page links to them instead of repeating them.

## Everything is a plugin

The kernel does one thing: show the file it was given, as much as fits on the
screen, and load plugins. Cursor movement, key bindings and the status line
are plugins, and so will tabs, syntax highlighting and LSP be. With no
plugins, `axon FILE` shows the file and nothing else; `Ctrl-C` quits.

The rule for what goes in the kernel: if something has more than one sensible
design, it is a plugin. Keymaps, modes, cursor semantics and UI are matters of
taste, so they stay out. Decoding terminal escape sequences into key events
has one sensible implementation, so the kernel does it; what a key *means* is
up to plugins.

What the kernel does contain:

- the plugin loader,
- registries for services, commands and events,
- screen regions, the cell grid and the renderer,
- the main loop (stdin, resize, fds, timers, cross-thread posts),
- the `buffer` service (the file, read-only) and the `view` service (draws the
  buffer into the main area),
- terminal handling, logging and the config file.

The kernel registers `buffer` and `view` through the same registry plugins
use, at the lowest possible priority, so a plugin can wrap or replace them
like any other service.

The kernel exports no symbols for plugins to link against. A plugin gets
everything through the `struct axon_host *` passed to its `init`: a table of
function pointers, one per plugin, so the kernel always knows who is calling.
The host table is versioned the same way services are. See
[the host](@/plugins/anatomy.md#the-host).

The plugin API is the product. The kernel's internals can change freely; the
C ABI is what plugins depend on, so it gets the design care.

## Services, commands and events

Plugins reach each other in three ways.

**Services** are typed function tables. A service has a name, a major and a
minor version, and a struct of function pointers whose first field is its
`size` and whose functions take a `void *self` first. A consumer looks the
service up once with `get` and calls through it directly. A plugin can
`provide` a service, `replace` the base implementation, or `wrap` it: a
wrapper receives a `next` reference and calls through it to the layer below.
`get` and `next` return stable reference objects whose target the kernel
updates when the chain changes, so a plugin holds the reference and reads
`vtable` and `self` through it at call time. A breaking change gets a new
major and a new struct, a `_v2` next to the `_v1`, and a provider may offer
both. See [services](@/plugins/services.md).

**Commands** are named actions a user or a key binding invokes by name:
`cursor.down`, `quit`. They are the integration point for keymaps, a future
command line and the config. See [commands and events](@/plugins/commands-and-events.md).

**Events** are broadcasts: `subscribe` and `emit` by name, with a payload
struct documented next to the event name. Handlers run in priority order and
a handler can consume the event, which stops it. The kernel emits `startup`,
`diagnostics`, `shutdown`, `key` and `resize`. See the
[event reference](@/reference/events.md).

### Why not dynamic calls

The alternative considered was dynamic named calls for everything, such as
`call("cursor.move", args)` with generic key/value arguments. It is flexible
and easy to script, but every call pays for a string lookup and for packing
arguments, which lands on hot paths like rendering and cursor movement; type
errors only show up at runtime; and versioning is vague.

Typed function tables are compiled against a header, checked by the compiler
and versioned explicitly, at the cost of a header per service. Named
commands keep the by-name flexibility where it belongs: actions a person or a
binding triggers.

A kernel-mediated design, where plugins talk only through commands and events,
was rejected too. Letting plugins offer services to each other keeps the
kernel small and lets plugins define things like "the cursor". Plugins must
also be able to override, not only add: `replace` and `wrap` exist so a
plugin can have the final say over another plugin's service.

## Static manifests

A plugin's descriptor declares up front which services it `provides`,
`replaces` and `wraps`, and which it depends on (`deps`). The loader reads
every descriptor before it calls any `init`, so it knows the whole
service graph and every service conflict in advance. It settles conflicts and
missing dependencies, skips the losers without ever starting them, and orders
the rest so each plugin starts after the plugins it depends on or wraps.

The declarations bind both ways: registering a service that was not declared
fails, and finishing `init` without registering a declared one skips the
plugin. If a plugin's `init` fails, whatever it registered is removed again.

Dependencies name services, not plugins. Any plugin that provides `cursor` v1
satisfies the bundled `motions` plugin, so replacing a plugin never means
editing its dependents.

Commands, event subscriptions and screen regions are not declared. Those
conflicts are settled at runtime, and the plugin that loses keeps running.
See [why the service lists are static](@/plugins/anatomy.md#why-the-service-lists-are-static)
and the [lifecycle](@/plugins/anatomy.md#lifecycle).

## Priority

Every plugin has a priority, a signed 32-bit integer (the bundled plugins use
`0`). One rule covers every use: higher priority is closer to the user and
has the final say.

- A service conflict goes to the higher priority; the loser is skipped.
  Plugins that need the service are skipped only if no provider is left.
  When several plugins tie for the highest priority, every one of them is
  skipped.
- A command name stays with the higher priority.
- An absolute screen row goes to the higher priority.
- Event handlers run highest first, so the closest to the user can consume.
- Wrappers stack by priority: the highest wraps outermost.
- Edge regions: the highest sits nearest the edge.

Wrappers, commands, rows and event handlers are ordered by priority whenever
they are registered; registration order only breaks ties. Start order is the
one place where low comes first: among plugins that are ready to start, the
lowest priority starts first, then name order.

The config can override any plugin's priority, and its `[conflicts]` section
can name the winner of a specific conflict. Every conflict becomes a
diagnostic, so the losers are visible. See
[priority](@/plugins/anatomy.md#priority) and
[configuration](@/using/configuration.md#conflicts).

## Regions

The screen is shared through regions, claimed at runtime with
`claim_region`. There are two kinds.

- **Edge strips** take a number of rows at the top or bottom, or columns at
  the left or right, from what is still free. They stack: two plugins that
  each want two rows at the bottom get the bottom four, the higher priority
  nearest the edge. Edge strips never conflict with each other.
- **Absolute rows** reserve one exact row, counted from the top, or from the
  bottom when negative (`-1` is the last row). Two claims on the same row
  conflict; the higher priority gets it and the other region is empty.

Layout places absolute rows first. Then every edge strip, on all four sides,
is placed in one priority order, each across the full span of what is left.
So a high-priority status line on the bottom spans the full width under a
lower-priority file tree on the left, and the other way round if their
priorities flip. A top or bottom strip stops at the next absolute row. What
remains is the main area, owned by the `view` service; it is the largest band
of rows left free of absolute rows.

Layout runs before `startup`, again after it, and on every resize. A region
that no longer fits gets zero size and is not drawn.

A plugin draws only into regions it owns, through the host; drawing is
clipped to the region. The kernel keeps a front and a back cell grid, draws a
frame into the back grid, and writes only the difference. Frames happen when
something asked for a redraw, at most once per loop iteration. See
[regions and drawing](@/plugins/regions-and-drawing.md).

## The main loop

One thread runs all plugin code. The loop waits in `poll(2)` on standard
input, the resize pipe, the file descriptors plugins watch and the earliest
timer, then runs ready fd callbacks, due timers, callbacks posted from other
threads, and a frame if one was requested.

Editor state is single-threaded, so plugins need no locks to use services or
draw. A plugin that does slow work can run its own thread and hand results
back with `post`, the only host function that is safe to call from another
thread. Long-running work inside a callback blocks the editor, the same as
anywhere else in the loop. See [main loop and threads](@/plugins/main-loop.md).

## Crash safety

A plugin is a shared object loaded into the axon process. It is not isolated:
a plugin that dereferences a bad pointer crashes axon.

What the kernel guarantees is that a crash does not leave the terminal broken.
While axon runs, the terminal is in raw mode on the alternate screen. The
kernel restores the saved terminal settings, leaves the alternate screen and
shows the cursor on a normal exit, from an `atexit` handler, and from a signal
handler for `SIGSEGV`,
`SIGABRT`, `SIGBUS`, `SIGFPE`, `SIGILL`, `SIGTRAP`, `SIGSYS`, `SIGTERM`,
`SIGHUP`, `SIGINT` and `SIGQUIT`. The handler runs on an alternate signal
stack, so a stack overflow is covered too. After restoring the terminal it
re-raises the signal with its default action, so the process still ends the
way that signal normally ends it.

A crash skips the rest of shutdown: no `shutdown` event, no `deinit`, and no
diagnostics summary after exit. `SIGKILL` cannot be caught, so after one the
terminal stays in raw mode on the alternate screen.

Failures that are not crashes are contained. A plugin that is incompatible,
conflicts, lacks a dependency or fails its `init` is skipped and reported as a
[diagnostic](@/using/diagnostics.md); axon always starts.

## ABI

The ABI is plain C, so a plugin can be written in any language that produces a
shared object exporting a C symbol. The structs that may grow (the
descriptor, the region spec, the host table and every service vtable) start
with their `size`, so members can be appended without breaking older
plugins.

{% <callout kind="abi" title="ABI stability"> %}
ABI 0.x may change before 1.0; from 1.0 append-only within a major, breaking changes need a new major.
{% </callout> %}

See [versioning](@/plugins/versioning.md).
