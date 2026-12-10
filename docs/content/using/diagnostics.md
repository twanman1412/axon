+++
title = "Diagnostics"
description = "How axon reports problems, where to find them and what the common ones mean."
weight = 40
+++

A plugin that cannot load, a conflict, a bad config line or an unreadable file
never stops axon. The problem is recorded as a diagnostic and axon carries on
without the thing that failed.

## Where diagnostics show up

- **Banner.** While there are diagnostics, the first screen row shows, in
  reverse video:

  ```text
  axon: 2 plugin problems (first message), see /home/you/.local/state/axon/axon.log
  ```

  The count reads `1 plugin problem` when there is one. The text in
  parentheses is the first message. The banner goes away on the first key
  press. A plugin can take it over by consuming the `diagnostics` event, which
  carries every message; then the kernel never draws it.
- **Log.** Each diagnostic is appended to `axon.log` at level `WARN` with the
  source `diag`. A log line is `TIMESTAMP LEVEL [source] message`, for example
  `2026-12-10T09:30:00 WARN [diag] statusline skipped: cursor v1 missing`.
  Plugins write their own lines with their name as the source. The default
  path is `~/.local/state/axon/axon.log`, or `$XDG_STATE_HOME/axon/axon.log`.
- **Summary.** After axon leaves the alternate screen it prints:

  ```text
  axon: 2 plugin problems:
    - first message
    - second message
  see /home/you/.local/state/axon/axon.log
  ```

## What they say

Every message names what was affected and why. The ones you will meet most:

- `PLUGIN skipped: SERVICE vN missing`: a plugin needs a service nobody
  offers. Install or enable the plugin that provides it.
- `PLUGIN skipped: conflicts with OTHER over SERVICE vN` and
  `PLUGIN skipped: tie with OTHER over SERVICE vN`: two plugins offer the same
  service. Pick one with a `[conflicts]` entry, change a priority, or disable
  one; see [configuration](@/using/configuration.md#conflicts).
- `PLUGIN skipped: init failed`: the plugin refused to start. If it gave a
  reason, it is in `axon.log` under the plugin's name.
- `PLUGIN row N lost to OTHER` and `PLUGIN command NAME lost to OTHER`: two
  plugins wanted the same screen row or command. Both keep running; the loser
  just goes without.
- `config line N: expected key = value`: a line in the config file could not
  be read and was ignored.

The [diagnostics reference](@/reference/diagnostics.md) lists every message
and exactly when it is raised.

## Not diagnostics

Two startup errors go straight to standard error and exit with status 1
instead: `axon: out of memory` and `axon: stdin is not a terminal`. See
[command line](@/using/command-line.md).
