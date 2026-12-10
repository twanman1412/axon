<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/static/img/logo-dark.svg">
    <img src="docs/static/img/logo.svg" alt="axon" width="160">
  </picture>
</p>

<p align="center"><strong>A terminal-editor kernel where everything is a plugin.</strong></p>

<p align="center">
  <img alt="ABI v0.1" src="https://img.shields.io/badge/ABI-v0.1-903F00?style=flat-square">
  <img alt="C23" src="https://img.shields.io/badge/C-23-006A63?style=flat-square">
  <a href="LICENSE"><img alt="MIT" src="https://img.shields.io/badge/license-MIT-903F00?style=flat-square"></a>
  <a href="https://axon.twankuipers.nl"><img alt="docs" src="https://img.shields.io/badge/docs-axon.twankuipers.nl-006A63?style=flat-square"></a>
  <a href="https://github.com/twanman1412/axon/actions/workflows/cmake-single-platform.yml"><img alt="build" src="https://img.shields.io/github/actions/workflow/status/twanman1412/axon/cmake-single-platform.yml?branch=master&label=build&labelColor=903F00&style=flat-square"></a>
  <a href="https://github.com/twanman1412/axon/actions/workflows/docs.yml"><img alt="docs build" src="https://img.shields.io/github/actions/workflow/status/twanman1412/axon/docs.yml?branch=master&label=docs%20build&labelColor=903F00&style=flat-square"></a>
</p>

## What it is

axon is a terminal editor that should feel like the end of your nerves:
completely yours and blazingly fast. The kernel does one thing: show the file
you gave it, as much as fits on screen, and load your plugins. Everything else
is a plugin: cursor movement, Vim motions, tabs, LSP, syntax highlighting,
status lines.

The C ABI between the kernel and its plugins is the real product. Plugins are
shared objects that talk to the host through a versioned struct of function
pointers. ABI 0.x may change before 1.0; from 1.0 it is append-only within a
major, and breaking changes need a new major.

## Quick start

You need CMake 3.23 or newer, a C23 compiler and a C++20 compiler.

```sh
cmake -B build && cmake --build build
ctest --test-dir build --output-on-failure
./build/axon --plugin-dir build/plugins FILE
```

Usage: `axon [--plugin-dir DIR] [--version] [FILE]`.

With no plugins the kernel only shows the file, and Ctrl-C quits. With the
bundled plugins, `h` `j` `k` `l` move and `q` quits. Ctrl-C quits when no
plugin consumed the key.

To install the plugins and switch one off, see
[getting started](https://axon.twankuipers.nl/getting-started/).

## Bundled plugins

| Plugin | Adds |
| --- | --- |
| `cursor` | The cursor and the `cursor` service. |
| `motions` | `h` `j` `k` `l` and `q`. |
| `statusline` | A status line on the bottom edge. |

Each is an ordinary plugin; disable or replace any of them. Details in
[bundled plugins](https://axon.twankuipers.nl/using/bundled-plugins/).

## A minimal plugin

This is `examples/hello/hello.c`, built to `build/examples/hello.so`. It
registers the command `hello.greet`.

```c
#include "axon/axon.h"

static int greet(const struct axon_host *h, const char *args, void *ud) {
    (void)args;
    (void)ud;
    h->log(h, AXON_LOG_INFO, "hello from a plugin");
    return AXON_OK;
}

static int hello_init(const struct axon_host *h, void **ctx) {
    *ctx = NULL;
    return h->register_command(h, "hello.greet", greet, NULL);
}

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "hello",
    .version = "0.1",
    .init = hello_init,
};
```

## Documentation

Everything lives at [axon.twankuipers.nl](https://axon.twankuipers.nl).

- [Getting started](https://axon.twankuipers.nl/getting-started/)
- [Writing plugins](https://axon.twankuipers.nl/plugins/)
- [Reference](https://axon.twankuipers.nl/reference/)
- [Architecture](https://axon.twankuipers.nl/architecture/)
- [FAQ](https://axon.twankuipers.nl/faq/)

## Roadmap

Goals per planned version are in [ROADMAP.md](ROADMAP.md).

## Licence

MIT. See [LICENSE](LICENSE).
