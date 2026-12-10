+++
title = "C++ plugins"
description = "Write a plugin in C++20: linkage, designated initialisers and exceptions."
weight = 80
+++

The ABI is C, so any language that can export a C symbol can implement a
plugin. C++ needs no glue: the headers carry their own `extern "C"` guards and
`AXON_PLUGIN` handles the descriptor's linkage.

## The descriptor and `extern "C"`

In C++ a `const` object at namespace scope has internal linkage, and a name
with C++ linkage is mangled. Either would hide the descriptor from the
kernel's `dlsym("axon_plugin")`. `axon.h` therefore defines `AXON_PLUGIN`
differently for C++:

```c
/* In C++ a const object has internal linkage, so the C++ form gives the
 * descriptor C linkage (an extern definition) explicitly. */
#ifdef __cplusplus
#define AXON_PLUGIN extern "C" AXON_EXPORT const struct axon_plugin_desc axon_plugin
#else
#define AXON_PLUGIN AXON_EXPORT const struct axon_plugin_desc axon_plugin
#endif
```

Write `AXON_PLUGIN = { ... };` in C++ exactly as in C, and do not add your own
`extern "C"` around it.

C++20 designated initialisers must name the fields in declaration order, and
GCC's `-Wextra` warns about every field left out. List them all:

{% <tabs> %}
{% <tab label="C"> %}
```c
AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "hello",
    .version = "0.1",
    .init = hello_init,
};
```
{% </tab> %}
{% <tab label="C++"> %}
```cpp
AXON_PLUGIN = {
    .size = sizeof(axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "hello",
    .version = "0.1",
    .priority = 0,
    .deps = nullptr,
    .provides = nullptr,
    .replaces = nullptr,
    .wraps = nullptr,
    .init = hello_init,
    .deinit = nullptr,
};
```
{% </tab> %}
{% </tabs> %}

## A complete plugin

```cpp
#include "axon/axon.h"

#include <new>
#include <string>

namespace {

struct Greeter {
    std::string text = "hello from C++";
};

int greet(const axon_host *h, const char *args, void *ud) {
    (void)args;
    try {
        auto *g = static_cast<Greeter *>(ud);
        h->log(h, AXON_LOG_INFO, "%s", g->text.c_str());
        return AXON_OK;
    } catch (...) {
        return AXON_ERR; // never let an exception unwind into the kernel
    }
}

int init(const axon_host *h, void **ctx) {
    auto *g = new (std::nothrow) Greeter;
    if (!g)
        return AXON_ERR;
    if (h->register_command(h, "cxx.greet", greet, g) != AXON_OK) {
        delete g;
        return AXON_ERR;
    }
    *ctx = g;
    return AXON_OK;
}

void deinit(void *ctx) {
    delete static_cast<Greeter *>(ctx);
}

} // namespace

AXON_PLUGIN = {
    .size = sizeof(axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "cxx",
    .version = "0.1",
    .priority = 0,
    .deps = nullptr,
    .provides = nullptr,
    .replaces = nullptr,
    .wraps = nullptr,
    .init = init,
    .deinit = deinit,
};
```

Build it like a C plugin, with the C++ compiler:

```sh
c++ -std=c++20 -shared -fPIC -fvisibility=hidden -I include greeter.cpp -o greeter.so
```

The result links against the C++ runtime (`libstdc++.so` with GCC), which
must be installed where axon runs.

## Rules at the boundary

- **Callbacks are plain functions.** Every callback the host takes is a
  plain function pointer with a `void *ud` (or `void *self`) for state. Use
  free functions or static member functions, or lambdas without captures,
  and pass the object through `ud`.
- **No exceptions across the ABI.** The kernel is C. An exception that
  leaves a callback unwinds through C frames, which is undefined behaviour.
  Catch everything at the top of each callback and turn it into a return
  code, as `greet` does.
- **Allocate without throwing, or catch.** `init` reports failure by its
  return value; use `new (std::nothrow)` or a `try` block.
- **Keep static initialisers cheap.** The kernel `dlopen`s every plugin file
  before it checks the ABI version or whether the plugin is enabled, so the
  plugin's static constructors run even when the plugin is then disabled or
  skipped. Do real work in `init`.
- **Destroy in `deinit`.** Objects created in `init` are destroyed in
  `deinit`; join any threads there too (see
  [main loop and threads](@/plugins/main-loop.md#threads)).
