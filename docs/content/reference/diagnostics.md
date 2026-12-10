+++
title = "Diagnostics"
description = "Every diagnostic message axon can report, what raises it, and the banner, log and summary formats."
weight = 80
+++

A diagnostic is a problem axon recorded and carried on past: a plugin that
cannot load, a lost conflict, a bad config line, an unreadable file. For what
a user sees and does about them, read
[diagnostics](@/using/diagnostics.md) in using axon.

Plugins cannot add diagnostics; they log with
[`log`](@/reference/host-api.md#log) and fail `init` instead.

## Output

| Where | Format |
| --- | --- |
| Banner | `axon: N plugin problems (FIRST), see LOG`, or `axon: 1 plugin problem (FIRST), see LOG`, in reverse video on the first screen row. |
| Log | `TIMESTAMP WARN [diag] MESSAGE`, appended to `axon.log` as each diagnostic is raised. |
| Exit summary | `axon: N plugin problems:`, then `  - MESSAGE` per diagnostic, then `see LOG`, on standard output after axon leaves the terminal. |
| Event | The [`diagnostics`](@/reference/events.md#diagnostics) event carries every message raised by start-up. |

`FIRST` is the first message, `LOG` the log path:
`$XDG_STATE_HOME/axon/axon.log`, or `~/.local/state/axon/axon.log` without
`XDG_STATE_HOME`. `TIMESTAMP` is local time, `YYYY-MM-DDTHH:MM:SS`.

The banner is drawn while there is at least one diagnostic, no key has been
pressed yet, and no handler consumed the `diagnostics` event. It covers row 0
over whatever a plugin drew there. The summary is printed whenever there were
diagnostics, also when axon did not get a terminal.

## Messages

Placeholders: `FILE` is a file name in the plugin directory, `PLUGIN` and
`OTHER` are descriptor names, `SERVICE vN` is a service name and major
version; `PATH`, `REASON`, `N`, `NAME` and `A.B` are filled in as described.
Sections follow the order in which axon starts up.

### Config

| Message | Raised when |
| --- | --- |
| `config line N: expected key = value` | Line `N` of the config file is not blank, a comment, a `[section]` or a `key = value` pair with a non-empty key. The line is ignored. |
| `config: plugin.PLUGIN priority is not a number` | `priority` in `[plugin.PLUGIN]` is not a whole decimal number that fits in 32 bits. The descriptor's priority is used. |

### Reading the file

| Message | Raised when |
| --- | --- |
| `cannot read PATH: REASON` | The file named on the command line exists but cannot be opened or read; `REASON` is the system error text. The buffer starts empty. A file that does not exist is not an error. |

### Loading a plugin file

For each `*.so` in the plugin directory, in name order. These name the file.

| Message | Raised when |
| --- | --- |
| `FILE skipped: cannot load: REASON` | `dlopen` failed: a missing library, an undefined symbol, not a shared object. `REASON` is the `dlerror` text. |
| `FILE skipped: not an axon plugin` | The file does not export `axon_plugin`. |
| `FILE skipped: bad descriptor size` | The descriptor's `size` is below the ABI 0.1 descriptor's. |
| `FILE skipped: built for ABI A.B, axon has C.D` | The descriptor's `abi_major` differs from the kernel's, or its `abi_minor` is above the kernel's. |
| `FILE skipped: duplicate plugin name PLUGIN` | A file earlier in name order was loaded with the same descriptor name. |

A plugin with `enabled = false` in its section is skipped silently, before
the duplicate-name check.

### Resolving conflicts and dependencies

Before any `init` runs. These name the plugin.

| Message | Raised when |
| --- | --- |
| `PLUGIN skipped: conflicts with OTHER over SERVICE vN` | Both declare the service in `provides`, or both in `replaces`, and lost to `OTHER`: `OTHER` is named by `[conflicts] service.SERVICE`, or has the highest priority (if several tie there, they are skipped too). |
| `PLUGIN skipped: tie with OTHER over SERVICE vN` | Both have the highest priority for the service and no `[conflicts] service.SERVICE` entry names a contender. Every plugin in the tie is skipped. |
| `PLUGIN skipped: SERVICE vN missing` | No plugin still loading provides or replaces a service it lists in `deps` (at the minor it needs) or in `wraps`. Skips cascade to plugins that needed it. Also raised just before `init` when the provider was skipped during its own `init`. |
| `PLUGIN skipped: dependency cycle` | It is part of, or waits on, a cycle of dependencies, wraps and replacements, so it can never start. |

### Initialising a plugin

| Message | Raised when |
| --- | --- |
| `PLUGIN skipped: init failed` | `init` returned non-zero. Everything it registered, claimed, watched or scheduled is removed; `deinit` is not called. |
| `PLUGIN skipped: did not provide SERVICE vN` | `init` returned `0` without registering a service it declared in `provides`, `replaces` or `wraps`. `deinit` runs, then its registrations are removed. |

### Screen rows and commands

At any time while axon runs. The plugin keeps running; only the row or
command is lost.

| Message | Raised when |
| --- | --- |
| `PLUGIN row N lost to OTHER` | `PLUGIN` claimed absolute row `N` (as written, so `-1` for the last row) and `OTHER` got that screen row. Raised by any layout, so a resize can cause it: on a 24-row terminal `23` and `-1` are the same row. Reported once per plugin and `N`. |
| `PLUGIN command NAME lost to OTHER` | Command `NAME` was registered while owned; `PLUGIN` is the loser, `OTHER` the owner afterwards. A plugin that registers a name it already owns goes through the same rule, so without a `[conflicts]` entry naming it, it loses to itself. |

Edge regions never conflict and raise no diagnostic.

## Not diagnostics

These go to standard error and exit with status 1:
`axon: out of memory` and `axon: stdin is not a terminal`. A bad command line
prints the usage line and exits with status 2. See
[command line](@/using/command-line.md).
