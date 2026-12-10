+++
title = "Buffer service"
description = "buffer 1.0: read access to the open file, line by line."
weight = 50
+++

{{<badge text="buffer 1.0" />}}

`buffer` gives read access to the text being edited. The kernel provides it
before any plugin starts, from `include/axon/buffer.h`. Plugins may replace or
wrap it; `get` returns the outermost layer.

```c
#define AXON_BUFFER_SERVICE "buffer"
#define AXON_BUFFER_MAJOR 1
#define AXON_BUFFER_MINOR 0

typedef uint32_t axon_buffer_id;
struct axon_line {
    const char *utf8;
    size_t len;
};
```

```c
const struct axon_service_ref *buf =
    h->get(h, AXON_BUFFER_SERVICE, AXON_BUFFER_MAJOR, AXON_BUFFER_MINOR);
const struct axon_buffer_v1 *vt = buf->vtable;
struct axon_line first = vt->line(buf->self, vt->current(buf->self), 0);
```

- `axon_buffer_id` names a buffer. Get the current one from
  [`current`](#current); do not assume a value.
- `struct axon_line` is `len` bytes at `utf8`. It is not NUL-terminated. The
  line's `'\n'` is not included; a `'\r'` before it (CRLF files) is.

{% <callout kind="abi" title="Vtable size"> %}
`size` comes first and the struct grows append-only within major 1. Before
calling a member added in a later minor, check
`vtable->size >= offsetof(member) + sizeof(member)`. A replacement or wrapper
sets `size` to the `sizeof` of the version it fills.
{% </callout> %}

## The vtable

```c
struct axon_buffer_v1 {
    uint32_t size;
    axon_buffer_id (*current)(void *self);
    const char *(*path)(void *self, axon_buffer_id id);                /* NULL if unnamed */
    size_t (*line_count)(void *self, axon_buffer_id id);               /* always >= 1 */
    struct axon_line (*line)(void *self, axon_buffer_id id, size_t n); /* out of range -> {"", 0} */
};
```

Every function takes the layer's `self` first: pass `ref->self` from the ref
`get` returned.

### `size` {#size}

```c
uint32_t size;
```

`sizeof` the `struct axon_buffer_v1` version this layer fills.

### `current` {#current}

```c
axon_buffer_id (*current)(void *self);
```

The id of the buffer being edited. The kernel's buffer service has one
buffer.

### `path` {#path}

```c
const char *(*path)(void *self, axon_buffer_id id);                /* NULL if unnamed */
```

The file path given on the command line, exactly as given, or `NULL` when axon
was started without a file or `id` is unknown. A path that does not exist
yet is still returned. The string belongs to the service; in the kernel's
service it stays valid until exit.

### `line_count` {#line_count}

```c
size_t (*line_count)(void *self, axon_buffer_id id);               /* always >= 1 */
```

The number of lines, at least `1`: an empty file is one empty line. A
trailing newline ends the last line rather than starting a new one, so
`"a\n"` and `"a"` both have one line. An unknown `id` gives `1`.

### `line` {#line}

```c
struct axon_line (*line)(void *self, axon_buffer_id id, size_t n); /* out of range -> {"", 0} */
```

Line `n` (0-based), without its `'\n'`. Returns `{"", 0}` when `n` is at or
past `line_count` or `id` is unknown. In the kernel's service the bytes point
into the file contents, which never change while axon runs, so the pointer
stays valid until exit. The bytes are the file's, not validated as UTF-8.

## The kernel's buffer

- The file named on the command line is read whole at start-up. A file that
  does not exist gives an empty buffer with that path; one that cannot be read
  gives an empty buffer and the diagnostic `cannot read PATH: REASON`.
- 1.0 is read-only: there are no members that change the text.
