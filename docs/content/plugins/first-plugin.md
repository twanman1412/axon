+++
title = "Your first plugin"
description = "Build the hello example, load it and see what it does."
weight = 10
+++

The repository ships a complete plugin in `examples/hello/hello.c`. It
registers one command, `hello.greet`, that writes a line to the log.

{{<example path="hello/hello.c" lang="c" />}}

## What it does

- `AXON_PLUGIN` defines the exported descriptor `axon_plugin`. `.size`,
  `.abi_major` and `.abi_minor` tell the kernel which version of the C ABI the
  plugin was built against; see [versioning](@/plugins/versioning.md).
- `.name` is the plugin's identity: it names its config section
  `[plugin.hello]`, its log lines and its diagnostics. It must be unique.
- `.init` runs once at start-up with the host table. `hello_init` stores no
  state (`*ctx = NULL`) and registers the command. Its return value is the
  plugin's: `0` (`AXON_OK`) loads it, anything else skips it with
  `hello skipped: init failed`.
- `greet` runs when something calls `run_command(h, "hello.greet", args)`.
  It gets the plugin's own host, so `h->log` writes under the name `hello`.

Every other descriptor field is zero, which means: priority 0, no
dependencies, no services, no `deinit`. [Anatomy](@/plugins/anatomy.md)
covers each field.

## Build it out of tree

A plugin needs only the headers. Copy `include/` from the repository next to
`hello.c` and run:

```sh
cc -std=c23 -shared -fPIC -fvisibility=hidden -I include hello.c -o hello.so
```

- `-shared -fPIC` builds a shared object the kernel can `dlopen`.
- `-fvisibility=hidden` hides every symbol by default. `AXON_PLUGIN` marks the
  descriptor `visibility("default")`, so `axon_plugin` is the one symbol the
  plugin exports:

```sh
$ nm -D --defined-only hello.so
0000000000003de0 D axon_plugin
```

axon and its examples are built as C23. Add `-Wall -Wextra -Werror` to build
with the warnings the repository uses; `hello.c` builds clean with them.

## Build it in the repository

`cmake --build build` builds the example into `build/examples/hello.so`
(axon needs CMake 3.23 or newer, a C23 compiler and a C++20 compiler; see
[getting started](@/getting-started.md)). The target is an ordinary CMake
module library:

```cmake
add_library(hello MODULE examples/hello/hello.c)
set_target_properties(hello PROPERTIES PREFIX "" LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/examples
                      C_VISIBILITY_PRESET hidden)
target_include_directories(hello PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_compile_options(hello PRIVATE -Wall -Wextra -Werror)
```

`PREFIX ""` drops the `lib` prefix, so the file is `hello.so` and not
`libhello.so`. The examples build into `build/examples/` rather than
`build/plugins/`, so the tests never load them.

## Load it

axon loads every `*.so` in one directory. `--plugin-dir` replaces the default
directory rather than adding to it, so put the bundled plugins next to yours:

```sh
mkdir -p /tmp/axon-plugins
cp build/plugins/*.so build/examples/hello.so /tmp/axon-plugins/
./build/axon --plugin-dir /tmp/axon-plugins FILE
```

No banner on the first row means every plugin loaded. If `hello.so` was
skipped, the banner and `axon.log` say why; [diagnostics](@/using/diagnostics.md)
lists every message.

Nothing calls `hello.greet` yet, so nothing else happens. To call it from a
key, see [commands and events](@/plugins/commands-and-events.md#bind-a-key-to-a-command):
pressing the key then writes this to `axon.log`:

```text
2026-12-10T10:58:41 INFO [hello] hello from a plugin
```

## Something you can see

`examples/region/region.c` is the second example. It claims the top row of
the screen and writes `hello from a region` there in bold. It builds next to
`hello` into `build/examples/region.so`;
[regions and drawing](@/plugins/regions-and-drawing.md) walks through it.
