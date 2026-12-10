+++
title = "Versioning"
description = "The ABI version, size-first structs, and how services evolve within a major version."
weight = 90
+++

{{<badge text="ABI v0.1" />}}

{% <callout kind="abi" title="ABI stability"> %}
ABI 0.x may change before 1.0; from 1.0 append-only within a major, breaking changes need a new major.
{% </callout> %}

## The ABI version

`axon.h` defines the version a plugin is built against:

```c
#define AXON_ABI_MAJOR 0
#define AXON_ABI_MINOR 1
```

A plugin copies both into its descriptor. The kernel loads it when the major
versions are equal and the plugin's minor is not newer than the kernel's.
Otherwise the plugin is skipped with
`FILE skipped: built for ABI A.B, axon has C.D`. A plugin built against an
older minor keeps loading in a newer kernel of the same major; a plugin built
against a newer minor needs a kernel at least that new.

## Size-first structs

Every struct that crosses the ABI and may grow starts with `uint32_t size`:
the descriptor, the region spec, the host table and every service vtable.
From ABI 1.0 members are only ever appended (ABI 0.x may still change), so
`size` tells the reader which members the writer knew about.

| Struct | Written by | Rule |
| --- | --- | --- |
| `struct axon_plugin_desc` | plugin | `size = sizeof(struct axon_plugin_desc)`. The kernel skips a descriptor smaller than the smallest it knows (`bad descriptor size`). |
| `struct axon_region_spec` | plugin | `size = sizeof(struct axon_region_spec)`. `claim_region` rejects a smaller spec; members a smaller (older) spec lacks read as zero, and a larger (newer) spec's extra members are ignored. |
| `struct axon_host` | kernel | `size` is the host the kernel was built with. A plugin built against a newer minor is never loaded, so the host has every member the plugin's headers declare. |
| service vtables | provider or wrapper | `size = sizeof` the vtable struct version it was built against. |

Always set `size` with `sizeof`, and initialise these structs with designated
initialisers so appended members start at zero.

## Calling a newer member

Within a major version a service only grows. A consumer that calls a member
appended in a later minor must check the vtable's `size` first. The rule, from
`axon.h`:

```c
/* Service vtables and minors. A vtable's first field `size` is the authority
 * on which members it has; the registered minor alone is not (a wrapper
 * built against an older minor may sit in front of a newer provider). A
 * consumer calling a member appended in a later minor must first check
 * vtable->size >= offsetof(member) + sizeof(member). A wrapper must forward
 * (to the inner ref `wrap` returns) or fill every member of the struct
 * version it was built against, and set `size` to that version's sizeof. */
```

Why `size` and not the minor: `get` returns the outermost layer, and a
wrapper built against minor 0 may sit in front of a provider of minor 1. The
registered minor says 1; the vtable you call through only has the minor 0
members.

```c
#include "axon/axon.h"
#include "axon/buffer.h"

#include <stddef.h>

/* Does this vtable have `member`? Required before calling a member that was
 * appended in a later minor than the one the service first had. */
#define HAS_MEMBER(vt, type, member) \
    ((vt)->size >= offsetof(type, member) + sizeof(((type *)0)->member))

size_t lines_or_zero(const struct axon_service_ref *buf);
size_t lines_or_zero(const struct axon_service_ref *buf) {
    const struct axon_buffer_v1 *vt = buf->vtable;
    if (!HAS_MEMBER(vt, struct axon_buffer_v1, line_count))
        return 0;
    return vt->line_count(buf->self, vt->current(buf->self));
}
```

`buffer` is at 1.0, so `line_count` is from the first minor and needs no
check; the function shows the pattern for a member added later. Members of a
service's first minor are always there: every layer fills at least the
version it was built against.

Asking `get` for a higher `min_minor` is not a substitute for the check: it
compares the minor the base registered, not what the outermost layer fills.

## Service versions

- **Major** is part of the service's identity. `cursor` v1 and `cursor` v2
  are different services; a breaking change means a new major with a new
  struct (`struct axon_cursor_v1` would be followed by a `_v2` struct), and a
  provider may offer both.
- **Minor** grows the vtable append-only. `deps` and `get` name the minimum
  minor the plugin needs. For `deps` the loader compares it with the minor the
  provider declares in its descriptor's `provides` or `replaces`; `get`
  compares it with the minor the provider registered.

Your own services follow the same rule by convention: `size` first, append
only within a major, a new major and struct for a breaking change.
