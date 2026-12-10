+++
title = "Services"
description = "Use, provide, replace and wrap services: the kernel's, the bundled plugins' and your own."
weight = 30
+++

A service is a named, versioned table of functions. Plugins depend on
services, never on other plugins by name: any plugin that provides `cursor`
version 1 satisfies a plugin that needs it.

A service is identified by its name and major version. Behind that identity
sits a chain: one base implementation, provided or replaced, and any number of
wrappers on top. Each layer is a vtable and a `self` pointer:

- The vtable is a struct of function pointers. Its first field is `uint32_t
  size`, so it can grow append-only within a major version.
- Each function takes `void *self` first. `self` is whatever pointer the layer
  registered; the kernel never looks at it.

## Services you can use

| Service | Version | Struct | Header | Offered by |
| --- | --- | --- | --- | --- |
| `buffer` | 1.0 | `struct axon_buffer_v1` | `axon/buffer.h` | the kernel |
| `view` | 1.0 | `struct axon_view_v1` | `axon/view.h` | the kernel |
| `cursor` | 1.0 | `struct axon_cursor_v1` | `cursor/cursor.h` | the bundled cursor plugin |

`buffer` gives read access to the open file, line by line. `view` owns the
main area of the screen and draws the buffer into it. The member lists are in
the [buffer](@/reference/buffer-service.md), [view](@/reference/view-service.md) and
[cursor](@/reference/cursor-service.md) reference pages.

The kernel registers `buffer` and `view` itself, before any plugin starts, so
plugins can replace or wrap them like any other service.

`cursor.h` lives in `plugins/cursor/`. The bundled plugins build with
`-I plugins` and include `"cursor/cursor.h"`; out of tree, copy the header.

## Use a service

Declare it in `deps`, then fetch it in `init` with `get`:

```c
const struct axon_service_ref *(*get)(const struct axon_host *, const char *name, uint32_t major, uint32_t min_minor);
```

`get` returns the service's outermost layer, or `NULL` when nobody offers it
or the registered minor is below `min_minor`. Because the plugin declared the
dependency, the kernel starts it only after the provider, so in `init` the
service is there.

Keep the returned `struct axon_service_ref *` and read `vtable` and `self`
through it on every call. The ref is a stable pointer, but what it points to
changes when a wrapper is added or a replacer takes over.

```c
#include "axon/axon.h"
#include "axon/buffer.h"

static const struct axon_service_ref *buffer; /* hold the ref, not the vtable */

static int lines_cmd(const struct axon_host *h, const char *args, void *ud) {
    (void)args;
    (void)ud;
    const struct axon_buffer_v1 *vt = buffer->vtable; /* read at call time */
    axon_buffer_id id = vt->current(buffer->self);
    h->log(h, AXON_LOG_INFO, "%zu lines", vt->line_count(buffer->self, id));
    return AXON_OK;
}

static int lines_init(const struct axon_host *h, void **ctx) {
    *ctx = NULL;
    buffer = h->get(h, AXON_BUFFER_SERVICE, AXON_BUFFER_MAJOR, AXON_BUFFER_MINOR);
    if (!buffer)
        return AXON_ERR;
    return h->register_command(h, "lines.count", lines_cmd, NULL);
}

static const struct axon_service_decl deps[] = {
    {AXON_BUFFER_SERVICE, AXON_BUFFER_MAJOR, AXON_BUFFER_MINOR},
    {0},
};

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "lines",
    .version = "0.1",
    .deps = deps,
    .init = lines_init,
};
```

A member added to a service in a later minor may be missing from the vtable
you get; check `size` before calling it. See
[versioning](@/plugins/versioning.md#calling-a-newer-member).

## Provide a service

Publish a header for the service: its name, version and vtable struct, with
`size` first.

```c
#include <stdint.h>

#define GREETING_SERVICE "greeting"
#define GREETING_MAJOR 1
#define GREETING_MINOR 0

struct greeting_v1 {
    uint32_t size;
    const char *(*text)(void *self);
};
```

Declare it in `provides` and register it in `init`:

```c
#include "axon/axon.h"
#include "greeting.h"

static const char *text(void *self) {
    return self; /* self is whatever was passed to provide */
}

static const struct greeting_v1 vtable = {
    .size = sizeof(struct greeting_v1),
    .text = text,
};

static char hello[] = "hello";

static int greeting_init(const struct axon_host *h, void **ctx) {
    *ctx = NULL;
    return h->provide(h, GREETING_SERVICE, GREETING_MAJOR, GREETING_MINOR, &vtable, hello);
}

static const struct axon_service_decl provides[] = {
    {GREETING_SERVICE, GREETING_MAJOR, GREETING_MINOR},
    {0},
};

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "greeting",
    .version = "0.1",
    .provides = provides,
    .init = greeting_init,
};
```

```c
int (*provide)(const struct axon_host *, const char *name, uint32_t major, uint32_t minor, const void *vtable, void *self);
```

| Returns | When |
| --- | --- |
| `AXON_OK` | Registered. |
| `AXON_ERR_UNDECLARED` | The service is not in the plugin's `provides`. |
| `AXON_ERR_CONFLICT` | The service already has a base. |
| `AXON_ERR` | `vtable` is `NULL`, or out of memory. |

The vtable and `self` must stay valid while the plugin is loaded; a `static
const` vtable is the usual choice.

When two plugins provide the same service, the kernel settles it before either
starts: the higher priority stays and the other is skipped, unless a
`[conflicts] service.NAME` entry names the winner. If several tie for the
highest priority and no entry names one, all of them are skipped with
`tie with OTHER over SERVICE vN`. Since plugins usually keep priority `0`, a
tie is what two providers of one service get by default. See
[configuration](@/using/configuration.md#conflicts).

A new major version is a different service: a breaking change gets a new
struct (`greeting_v2`) and a new major, and a plugin may provide both.

## Replace a service

`replace` swaps the base implementation. Declare the service in `replaces`
and call:

```c
int (*replace)(const struct axon_host *, const char *name, uint32_t major, uint32_t minor, const void *vtable, void *self);
```

It returns the same codes as `provide`, with `AXON_ERR_UNDECLARED` for a
service not in `replaces` and `AXON_ERR_CONFLICT` when another plugin already
replaced it. The replacer becomes the base;
wrappers already on the chain stay on top. A replacer starts after the
plugin that provides the service, and if nobody provides it, the replacer
acts as the provider. Two replacers of one service are a conflict, settled
like two providers. If the replacer is skipped after its `init`, the base it
displaced comes back.

`replace` gives no reference to the implementation it displaces. To build on
the existing behaviour, wrap instead.

## Wrap a service

A wrapper sits in front of the base and decides what to pass down. Declare the
service in `wraps` (only the name and major are checked) and call:

```c
const struct axon_service_ref *(*wrap)(const struct axon_host *, const char *name, uint32_t major, const void *vtable, void *self);
```

`wrap` returns `next`, the ref to the layer below, or `NULL` when the service
is not declared in `wraps` or has no base. Wrappers are ordered by priority:
higher priority wraps outermost; on equal priority the earlier `wrap` is
inner. A lower-priority wrapper can therefore insert itself beneath yours
later, so read `next->vtable` and `next->self` at call time, never copy them.

This wrapper forwards every `view` call and, after the inner `draw`, marks the
top-right corner of the main area:

```c
#include "axon/axon.h"
#include "axon/view.h"

static const struct axon_service_ref *next; /* the layer below; read at call time */

#define NEXT ((const struct axon_view_v1 *)next->vtable)

static size_t w_top_line(void *self) {
    (void)self;
    return NEXT->top_line(next->self);
}
static void w_set_top_line(void *self, size_t n) {
    (void)self;
    NEXT->set_top_line(next->self, n);
}
static uint32_t w_height(void *self) {
    (void)self;
    return NEXT->height(next->self);
}
static uint32_t w_width(void *self) {
    (void)self;
    return NEXT->width(next->self);
}
static void w_set_cursor(void *self, axon_pos pos) {
    (void)self;
    NEXT->set_cursor(next->self, pos);
}
static void w_draw(void *self, const struct axon_host *h, axon_region main) {
    (void)self;
    NEXT->draw(next->self, h, main); /* the text first, then our mark on top */
    uint32_t rows, cols;
    h->region_size(h, main, &rows, &cols);
    struct axon_style mark = {AXON_COLOR_DEFAULT, AXON_COLOR_DEFAULT, AXON_ATTR_REVERSE};
    if (rows > 0 && cols >= 4)
        h->draw_text(h, main, 0, cols - 4, "[RO]", 4, mark);
}

static const struct axon_view_v1 vtable = {
    .size = sizeof(struct axon_view_v1), /* the version this wrapper fills */
    .top_line = w_top_line,
    .set_top_line = w_set_top_line,
    .height = w_height,
    .width = w_width,
    .set_cursor = w_set_cursor,
    .draw = w_draw,
};

static int readonly_init(const struct axon_host *h, void **ctx) {
    *ctx = NULL;
    next = h->wrap(h, AXON_VIEW_SERVICE, AXON_VIEW_MAJOR, &vtable, NULL);
    return next ? AXON_OK : AXON_ERR;
}

static const struct axon_service_decl wraps[] = {
    {AXON_VIEW_SERVICE, AXON_VIEW_MAJOR, AXON_VIEW_MINOR},
    {0},
};

AXON_PLUGIN = {
    .size = sizeof(struct axon_plugin_desc),
    .abi_major = AXON_ABI_MAJOR,
    .abi_minor = AXON_ABI_MINOR,
    .name = "readonly-mark",
    .version = "0.1",
    .wraps = wraps,
    .init = readonly_init,
};
```

The rules for a wrapper:

- Forward to `next`, or implement yourself, every member of the struct
  version you built against, and set `size` to that version's `sizeof`. A
  consumer trusts `size` to tell it which members exist.
- A wrapper sees only calls made through the service. The bundled cursor
  plugin's own commands (`cursor.down` and the rest) call its implementation
  directly, so a `cursor` wrapper does not see them; a plugin calling
  `move` through `get` does go through it.

### Drawing through `view`

Each frame the kernel calls `draw` on the outermost `view` layer and passes
the host of the plugin that registered it. A plugin that replaces or wraps
`view` may draw into `AXON_REGION_MAIN`; other plugins cannot. See
[regions and drawing](@/plugins/regions-and-drawing.md#the-main-area).
