+++
title = "Command line"
description = "Usage, options, exit codes and the files axon reads and writes."
weight = 10
+++

```text
axon [--plugin-dir DIR] [--version] [FILE]
```

## Options

| Argument | Meaning |
| --- | --- |
| `FILE` | The file to show. At most one. A missing file gives an empty buffer with that name. |
| `--plugin-dir DIR` | Load plugins from `DIR` instead of the default plugin directory. |
| `--version` | Print `axon 0.1.0` to standard output and exit with status 0. |
| `--` | End of options. The next argument is a file name, even if it starts with `-`. |

A lone `-` is treated as a file name. Any other argument starting with `-`,
a second file, or `--plugin-dir` without a value prints
`usage: axon [--plugin-dir DIR] [--version] [FILE]` to standard error and exits
with status 2. Arguments are processed in order, so `--version` ends the run
as soon as it is reached.

## Exit codes

| Code | Meaning |
| --- | --- |
| `0` | Normal exit, quitting from the editor, and `--version`. |
| `1` | Startup failed: `axon: out of memory`, or `axon: stdin is not a terminal` when standard input is not a terminal. |
| `2` | Usage error. |

## Files and directories

| Path | Use |
| --- | --- |
| `~/.config/axon/config` | [Configuration](@/using/configuration.md). Read once at start; a missing file is an empty config. |
| `~/.config/axon/plugins/` | Default plugin directory. Every `*.so` in it is a candidate, tried in name order. |
| `~/.local/state/axon/axon.log` | Log file, opened for appending. Parent directories are created. |

`XDG_CONFIG_HOME` replaces `~/.config` and `XDG_STATE_HOME` replaces
`~/.local/state`, when set and not empty.

## Quitting

The kernel registers the command `quit`. `Ctrl-C` runs it unless a plugin
consumed the key event first. The terminal is in raw mode, so `Ctrl-C` reaches
axon as a key, not as a signal. A fatal signal (`SIGTERM`, `SIGHUP`, `SIGINT`, `SIGSEGV` and
similar) restores the terminal and ends axon without the summary. The
bundled `motions` plugin binds `q` to `quit`.

## On exit

axon leaves the alternate screen and then prints the
[diagnostics](@/using/diagnostics.md) summary to standard output when there are
any problems.
