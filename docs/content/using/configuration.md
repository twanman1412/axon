+++
title = "Configuration"
description = "The config file: enabling plugins, priorities and conflict resolution."
weight = 20
+++

axon reads one file at start: `~/.config/axon/config`, or
`$XDG_CONFIG_HOME/axon/config` when `XDG_CONFIG_HOME` is set and not empty.
A missing file is the same as an empty one. The file is never written.

## Syntax

```ini
; a comment
# also a comment
[plugin.statusline]
enabled = false      ; trailing comment
```

- `[name]` starts a section. Section names are free text; the ones axon
  understands are `plugin.NAME` and `conflicts`.
- `key = value` sets a key in the current section. Whitespace around the key
  and the value is trimmed. Values are plain text: no quoting, no escapes.
- A line that starts with `;` or `#` is a comment. `;` or `#` after
  whitespace on a key or section line starts a trailing comment.
- Setting a key twice keeps the last value.
- A line that is neither a section nor `key = value` is reported as
  `config line N: expected key = value` and skipped.

## Plugin sections

`[plugin.NAME]` configures the plugin whose descriptor name is `NAME`. This is
the plugin's name, not its file name.

| Key | Value | Effect |
| --- | --- | --- |
| `enabled` | `false` | The plugin is not loaded. Any other value, or no key, leaves it enabled. |
| `priority` | integer | Replaces the priority in the plugin's descriptor. Must be a decimal number that fits in 32 bits; otherwise axon reports `config: plugin.NAME priority is not a number` and keeps the descriptor's value. |

`enabled = false` is checked after the plugin file is opened and its ABI
version is checked, so a plugin that is incompatible with this kernel still
produces a diagnostic even when disabled.

Other keys in a plugin's section belong to that plugin, which reads them
through the host. The bundled plugins read none.

### What priority does

Priority is a signed 32-bit integer; the bundled plugins use `0`.

- Initialisation order: a plugin always starts after the plugins it depends
  on. Among plugins that are ready, lower priority starts first, then name
  order.
- Conflicts: the higher priority wins (below).
- Event subscribers: higher priority is called first.

## Conflicts

When two plugins claim the same thing, the higher priority wins. The
`[conflicts]` section overrides that by naming the winner. Each value is a
plugin name.

```ini
[conflicts]
service.cursor = vim-cursor
row.-1 = clock
command.save = autosave
```

| Key | Resolves |
| --- | --- |
| `service.NAME` | Several plugins provide, or several replace, the service `NAME`. The named plugin stays; the others are skipped. |
| `row.N` | Several plugins claim the same absolute screen row. `N` is the row as the plugin asked for it: `0` is the first row and `-1` the last. The named plugin gets the row; the others lose it. |
| `command.NAME` | Several plugins register the command `NAME`. The named plugin keeps it. |

Only claims for an absolute row go through `row.N`. Edge regions, such as the
status line on the bottom edge, never conflict: they stack, each taking its
share of the screen. A plugin that wants the same edge as another ends up next
to it, and `[conflicts]` has no say.

Without a `[conflicts]` entry:

- Services: the highest priority stays and the rest are skipped. If several
  plugins tie for the highest priority, all are skipped with a
  `tie with` message.
- Rows: the highest priority wins; on a tie, the claim made first wins. The
  loser's region is empty.
- Commands: the higher priority wins; on a tie the plugin registered first
  keeps the name.

Each of these produces a [diagnostic](@/using/diagnostics.md), so you can see
what lost and copy the plugin names into a `[conflicts]` entry.
