+++
title = "Buffer service"
description = "buffer 1.1: the open file, line by line: read, edit and save it."
weight = 50
+++

{{<badge text="buffer 1.1" />}}

`buffer` holds the text being edited: read it line by line, change it with
[`replace`](#replace) and write it with [`save`](#save). The kernel provides it
before any plugin starts, from `include/axon/buffer.h`. Plugins may replace or
wrap it; `get` returns the outermost layer.

```c
#define AXON_BUFFER_SERVICE "buffer"
#define AXON_BUFFER_MAJOR 1
#define AXON_BUFFER_MINOR 1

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
/* A line's bytes stay valid until the next edit of its buffer. */
struct axon_buffer_v1 {
    uint32_t size;
    axon_buffer_id (*current)(void *self);
    const char *(*path)(void *self, axon_buffer_id id);                /* NULL if unnamed */
    size_t (*line_count)(void *self, axon_buffer_id id);               /* always >= 1 */
    struct axon_line (*line)(void *self, axon_buffer_id id, size_t n); /* out of range -> {"", 0} */
    /* 1.1 */
    int (*replace)(void *self, axon_buffer_id id, axon_pos from, axon_pos to, const char *utf8,
                   size_t len);
    int (*save)(void *self, axon_buffer_id id);
    bool (*modified)(void *self, axon_buffer_id id); /* changed since loaded or saved */
};
```

`replace`, `save` and `modified` are new in 1.1. Depend on minor `1` (as
`AXON_BUFFER_MINOR` does) or check `size` before calling them.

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
past `line_count` or `id` is unknown. The bytes stay valid until the next
edit of the buffer, by anyone: copy what you keep across a `replace` or a
`buffer.changed` event. They are the file's, not validated as UTF-8.

### `replace` {#replace}

```c
int (*replace)(void *self, axon_buffer_id id, axon_pos from, axon_pos to, const char *utf8,
               size_t len);
```

Replaces the text from `from` up to (not including) `to` with the `len`
bytes at `utf8`. Every edit is a `replace`:

| Edit | Call |
| --- | --- |
| Insert at `p` | `replace(self, id, p, p, text, len)` |
| Delete `[a, b)` | `replace(self, id, a, b, "", 0)` |
| Join line `n` and `n + 1` | `replace(self, id, {n, len_n}, {n + 1, 0}, "", 0)` |

A `'\n'` in the text starts a new line; to end a line in a CRLF file, insert
`"\r\n"`. Positions are byte offsets, as everywhere; `col` may equal the
line's length (its end). `utf8` may point into the buffer itself, such as a
line from [`line`](#line).

Returns `AXON_OK`, or `AXON_ERR` and changes nothing when `from` comes after
`to`, a line is at or past `line_count`, a `col` is past its line's end, `id`
is unknown, or memory runs out. After every successful call the service
emits [`buffer.changed`](@/reference/events.md#buffer-changed).

A wrapper sees every edit here; an undo plugin can read the old text with
`line` before forwarding.

### `save` {#save}

```c
int (*save)(void *self, axon_buffer_id id);
```

Writes the buffer to its [`path`](#path). Returns `AXON_ERR`, with `errno`
set, when the buffer is unnamed or the write fails; the buffer stays
modified. The kernel's service:

- writes a temporary file next to the target and renames it over the target,
  so a failed save leaves the old file whole;
- follows a symlink and replaces the file it points to;
- keeps the file's permissions (and, where allowed, owner); a new file gets
  `0666` less the umask;
- ends the file with `'\n'` when the loaded file did, or when it was empty or
  new. A file without a final newline is saved without one.

The `buffer.save` command calls `save` on the current buffer through the
outermost layer, and logs `cannot save PATH: REASON` when it fails.

### `modified` {#modified}

```c
bool (*modified)(void *self, axon_buffer_id id); /* changed since loaded or saved */
```

`true` after a successful `replace`, until the next successful `save`. A
`replace` that restores the old text still counts as a change.

## The kernel's buffer

- The file named on the command line is read whole at start-up. A file that
  does not exist gives an empty buffer with that path; one that cannot be read
  gives an empty buffer and the diagnostic `cannot read PATH: REASON`.
- The text is held in memory; every `replace` copies it once (fine for files
  of a few megabytes; a better structure can replace it without an API
  change).
