+++
title = "Types"
description = "Every type, constant and macro in axon.h outside the host table."
weight = 20
+++

All of these are in `include/axon/axon.h`. The key types are on
[keys](@/reference/keys.md), the event payloads on
[events](@/reference/events.md).

## Version and export macros

```c
#define AXON_ABI_MAJOR 0
#define AXON_ABI_MINOR 1
#define AXON_EXPORT __attribute__((visibility("default")))
#if defined(__GNUC__) || defined(__clang__)
#define AXON_PRINTF(fmt, args) __attribute__((format(printf, fmt, args)))
#else
#define AXON_PRINTF(fmt, args)
#endif
/* In C++ a const object has internal linkage, so the C++ form gives the
 * descriptor C linkage (an extern definition) explicitly. */
#ifdef __cplusplus
#define AXON_PLUGIN extern "C" AXON_EXPORT const struct axon_plugin_desc axon_plugin
#else
#define AXON_PLUGIN AXON_EXPORT const struct axon_plugin_desc axon_plugin
#endif
```

| Macro | Meaning |
| --- | --- |
| `AXON_ABI_MAJOR`, `AXON_ABI_MINOR` | The ABI the header describes. Copy both into the descriptor. |
| `AXON_EXPORT` | Default symbol visibility, so the descriptor is exported when building with `-fvisibility=hidden`. |
| `AXON_PRINTF` | printf format checking on GCC and Clang; empty elsewhere. Used by [`log`](@/reference/host-api.md#log). |
| `AXON_PLUGIN` | Declares the exported descriptor `axon_plugin`: write `AXON_PLUGIN = { ... };`. In C++ it adds `extern "C"`. |

{% <callout kind="abi" title="ABI version check"> %}
The loader accepts a plugin when its `abi_major` equals the kernel's and its
`abi_minor` is not above the kernel's. Otherwise it is skipped with
`FILE skipped: built for ABI A.B, axon has C.D`.
{% </callout> %}

## Results

```c
enum axon_result {
    AXON_OK = 0,
    AXON_ERR = -1,
    AXON_ERR_CONFLICT = -2,
    AXON_ERR_UNDECLARED = -3,
    AXON_ERR_NOT_FOUND = -4
};
enum axon_event_result { AXON_CONTINUE = 0, AXON_CONSUMED = 1 };
enum axon_log_level { AXON_LOG_DEBUG, AXON_LOG_INFO, AXON_LOG_WARN, AXON_LOG_ERROR };
```

| Value | Meaning |
| --- | --- |
| `AXON_OK` | Success. `init` returns `0` (this) to succeed; any other value skips the plugin. |
| `AXON_ERR` | Bad argument or out of memory. |
| `AXON_ERR_CONFLICT` | Someone else holds it: a service base, a replaced service, a command name, a watched fd. |
| `AXON_ERR_UNDECLARED` | `provide` or `replace` for a service not declared in the descriptor. |
| `AXON_ERR_NOT_FOUND` | `run_command` for a name nobody registered. |
| `AXON_CONTINUE` | An event handler passes the event on. |
| `AXON_CONSUMED` | An event handler stops the event; later handlers do not see it. |

`enum axon_log_level` is the `level` of [`log`](@/reference/host-api.md#log).

## Positions

```c
typedef struct axon_pos {
    size_t line;
    size_t col;
} axon_pos; /* 0-based, col = byte offset */
```

A position in a buffer. `line` is the 0-based line index; `col` is a 0-based
byte offset into the line, not a codepoint or display column.

## Plugin descriptor

```c
/* Exported by every plugin as `axon_plugin` (see AXON_PLUGIN). `size` must be
 * sizeof(struct axon_plugin_desc) as built: the struct may grow append-only,
 * and the loader skips a descriptor smaller than the smallest it knows. */
struct axon_plugin_desc {
    uint32_t size;
    uint32_t abi_major, abi_minor;
    const char *name, *version;
    int32_t priority;
    const struct axon_service_decl *deps; /* minor = minimum minor */
    const struct axon_service_decl *provides, *replaces, *wraps;
    int (*init)(const struct axon_host *host, void **ctx);
    void (*deinit)(void *ctx);
};
```

| Member | Rule |
| --- | --- |
| `size` | `sizeof(struct axon_plugin_desc)`. Smaller than the ABI 0.1 descriptor (through `deinit`): skipped with `bad descriptor size`. |
| `abi_major`, `abi_minor` | `AXON_ABI_MAJOR`, `AXON_ABI_MINOR`. |
| `name` | Required, unique. Names the config section `[plugin.NAME]`, log lines and diagnostics. A later file with a name already loaded is skipped. |
| `version` | Free text; the kernel does not read it. |
| `priority` | Signed; higher has the final say. `[plugin.NAME] priority` overrides it. |
| `deps` | Services used. `minor` is the minimum minor needed. |
| `provides`, `replaces`, `wraps` | Services `init` will `provide`, `replace` or `wrap`. For `wraps` only name and major count. |
| `init` | May be `NULL`. Called once with the plugin's host and a pointer to its context, which starts as `NULL`. Non-zero skips the plugin and removes what it registered; `deinit` is not called. |
| `deinit` | May be `NULL`. Called with the context at exit, in reverse start order, after `shutdown` (when it was emitted); also when the plugin is skipped for not registering a declared service. |

{% <callout kind="abi" title="Descriptor size"> %}
From ABI 1.0 the descriptor grows append-only within a major; ABI 0.x may
still change. The loader skips a
descriptor whose `size` is below the ABI 0.1 descriptor, so always set `size`
with `sizeof`.
{% </callout> %}

## Service declarations

```c
/* A service a plugin depends on or provides. Arrays end with {0}. */
struct axon_service_decl {
    const char *name;
    uint32_t major;
    uint32_t minor;
};
struct axon_service_ref {
    const void *vtable;
    void *self;
};
```

`struct axon_service_decl` lists are arrays ending with a `{0}` entry; a
`NULL` list is empty. A service is identified by `name` and `major`.

`struct axon_service_ref` is one layer of a service: its vtable and the `self`
to pass to it. [`get`](@/reference/host-api.md#get) and
[`wrap`](@/reference/host-api.md#wrap) return kernel-owned refs whose
contents change; read both members at call time.

## Callbacks

```c
typedef int (*axon_command_fn)(const struct axon_host *h, const char *args, void *ud);
typedef int (*axon_event_fn)(const struct axon_host *h, const char *event, const void *payload, void *ud);
typedef void (*axon_draw_fn)(const struct axon_host *h, axon_region region, void *ud);
typedef void (*axon_fd_fn)(const struct axon_host *h, int fd, uint32_t revents, void *ud);
typedef void (*axon_cb_fn)(const struct axon_host *h, void *ud);
```

Each receives the host of the plugin that registered it and the `ud` given
then. All run on the main thread.

| Type | Registered with | Notes |
| --- | --- | --- |
| `axon_command_fn` | [`register_command`](@/reference/host-api.md#register_command) | Passed back by `run_command`. |
| `axon_event_fn` | [`subscribe`](@/reference/host-api.md#subscribe) | `AXON_CONSUMED` stops the event; anything else passes it on. |
| `axon_draw_fn` | [`claim_region`](@/reference/host-api.md#claim_region) | Called each frame while the region has space. |
| `axon_fd_fn` | [`watch_fd`](@/reference/host-api.md#watch_fd) | `revents` are `poll(2)` bits. |
| `axon_cb_fn` | [`add_timer`](@/reference/host-api.md#add_timer), [`post`](@/reference/host-api.md#post) | |

## Regions

```c
typedef int32_t axon_region; /* < 0 = invalid */
#define AXON_REGION_MAIN 0
enum axon_region_kind { AXON_REGION_EDGE, AXON_REGION_ROW };
enum axon_edge { AXON_EDGE_TOP, AXON_EDGE_BOTTOM, AXON_EDGE_LEFT, AXON_EDGE_RIGHT };
/* `size` must be sizeof(struct axon_region_spec) as built (append-only growth);
 * claim_region rejects a smaller spec. Initialise with designated initialisers. */
struct axon_region_spec {
    uint32_t size;
    uint32_t kind;      /* enum axon_region_kind */
    uint32_t edge;      /* AXON_REGION_EDGE: enum axon_edge */
    uint32_t thickness; /* AXON_REGION_EDGE: rows (top/bottom) or cols (left/right) */
    int32_t row;        /* AXON_REGION_ROW: row < 0 counts from bottom */
};
```

- `axon_region` is a region handle. `claim_region` returns `1` or more, or
  `-1`. `AXON_REGION_MAIN` (`0`) is the main area, drawn by the `view` service.
- `AXON_REGION_EDGE` uses `edge` and `thickness`; `AXON_REGION_ROW` uses
  `row`. The other members are ignored.
- `row` `0` is the top row, `-1` the bottom row.

{% <callout kind="abi" title="Region spec size"> %}
`claim_region` rejects a spec smaller than the ABI 0.1 spec. It copies what
both sides know: members a smaller spec lacks are zero, members of a larger
spec are ignored.
{% </callout> %}

## Styles

```c
#define AXON_COLOR_DEFAULT 0xFFFFFFFFu /* else 0x00RRGGBB */
enum { AXON_ATTR_BOLD = 1, AXON_ATTR_ITALIC = 2, AXON_ATTR_UNDERLINE = 4, AXON_ATTR_REVERSE = 8 };
struct axon_style {
    uint32_t fg, bg;
    uint16_t attrs;
};
```

`fg` and `bg` are `AXON_COLOR_DEFAULT` for the terminal's own colour, or a
24-bit colour `0x00RRGGBB`, written as a true-colour escape sequence; the top
byte is ignored. `attrs` is a bitwise OR of `AXON_ATTR_BOLD`,
`AXON_ATTR_ITALIC`, `AXON_ATTR_UNDERLINE` and `AXON_ATTR_REVERSE`; other bits
are ignored.

## Event payloads

```c
struct axon_resize_event {
    uint32_t rows, cols;
};
struct axon_diagnostics_event {
    size_t count;
    const char *const *messages;
};
```

Described with their events on [events](@/reference/events.md).
`struct axon_key_event` is on [keys](@/reference/keys.md).
