+++
title = "Getting started"
description = "Build axon, load the bundled plugins and open a file."
weight = 10
+++

axon needs CMake 3.23 or newer, a C23 compiler and a C++20 compiler (the
project declares both languages and the tests build C++ targets). It runs on
Linux in a terminal.

## Build

```sh
cmake -B build && cmake --build build
ctest --test-dir build --output-on-failure
```

The build produces the `axon` executable, the bundled plugins in
`build/plugins/` (`cursor.so`, `motions.so`, `statusline.so`) and the example
plugins `build/examples/hello.so` and `build/examples/region.so`.

## Run

```sh
./build/axon --plugin-dir build/plugins FILE
```

With no plugins the kernel only shows the file, as much as fits on screen.
`Ctrl-C` quits. With the bundled plugins loaded, `h` `j` `k` `l` move the
cursor, `q` quits and a status line shows the file name and cursor position.
See [bundled plugins](@/using/bundled-plugins.md) for what each one does.

`FILE` is optional. If it does not exist, axon starts with an empty buffer that
carries that name. axon needs a terminal on standard input and exits with
status 1 otherwise; see [command line](@/using/command-line.md).

## Install plugins

axon loads every `*.so` in its plugin directory. Without `--plugin-dir` that
is `~/.config/axon/plugins`, or `$XDG_CONFIG_HOME/axon/plugins` when
`XDG_CONFIG_HOME` is set and not empty.

```sh
mkdir -p ~/.config/axon/plugins
cp build/plugins/*.so ~/.config/axon/plugins/
```

## Disable a plugin

Create `~/.config/axon/config` and switch a plugin off by its name:

```ini
[plugin.statusline]
enabled = false
```

The other keys are covered in [configuration](@/using/configuration.md).

## If something is skipped

A plugin that cannot load is skipped, not fatal. axon shows a banner on the
first screen row until the first key press, writes the problems to
`axon.log` and prints a summary when it exits. [Diagnostics](@/using/diagnostics.md)
lists every message.
