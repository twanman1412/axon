+++
title = "Keys"
description = "Key codes, modifiers, and exactly how terminal input decodes into key events."
weight = 40
+++

Each decoded key press is emitted as a [`key`](@/reference/events.md#key)
event with a `const struct axon_key_event *` payload.

```c
enum axon_key_code {
    AXON_KEY_CHAR = 1,
    AXON_KEY_ENTER,
    AXON_KEY_TAB,
    AXON_KEY_BACKSPACE,
    AXON_KEY_ESC,
    AXON_KEY_UP,
    AXON_KEY_DOWN,
    AXON_KEY_LEFT,
    AXON_KEY_RIGHT,
    AXON_KEY_HOME,
    AXON_KEY_END,
    AXON_KEY_PAGE_UP,
    AXON_KEY_PAGE_DOWN,
    AXON_KEY_DELETE
};
enum { AXON_MOD_SHIFT = 1, AXON_MOD_ALT = 2, AXON_MOD_CTRL = 4 };
struct axon_key_event {
    uint32_t code;
    uint32_t codepoint;
    uint32_t mods;
};
```

| Member | Meaning |
| --- | --- |
| `code` | An `enum axon_key_code` value. |
| `codepoint` | For `AXON_KEY_CHAR`, the Unicode codepoint; otherwise `0`. |
| `mods` | A bitwise OR of `AXON_MOD_SHIFT`, `AXON_MOD_ALT` and `AXON_MOD_CTRL`. |

## Key codes

| Code | Key |
| --- | --- |
| `AXON_KEY_CHAR` | A character; see `codepoint`. Also `Ctrl` and `Alt` with a character, except `Ctrl-H`, `Ctrl-I`, `Ctrl-J` and `Ctrl-M`. |
| `AXON_KEY_ENTER` | Enter, and `Ctrl-J`, `Ctrl-M`. |
| `AXON_KEY_TAB` | Tab, and `Ctrl-I`. |
| `AXON_KEY_BACKSPACE` | Backspace (byte `0x7F` or `0x08`), and `Ctrl-H`. |
| `AXON_KEY_ESC` | Escape. |
| `AXON_KEY_UP` | Up arrow. |
| `AXON_KEY_DOWN` | Down arrow. |
| `AXON_KEY_LEFT` | Left arrow. |
| `AXON_KEY_RIGHT` | Right arrow. |
| `AXON_KEY_HOME` | Home. |
| `AXON_KEY_END` | End. |
| `AXON_KEY_PAGE_UP` | Page up. |
| `AXON_KEY_PAGE_DOWN` | Page down. |
| `AXON_KEY_DELETE` | Delete (forward). |

## Modifiers

| Modifier | Set when |
| --- | --- |
| `AXON_MOD_SHIFT` | Only on arrows, Home, End, Page up/down and Delete, from the terminal's modifier parameter. A shifted character arrives as its own codepoint (`'A'`) with no mods. |
| `AXON_MOD_ALT` | The key was preceded by `ESC` (the terminal's Meta-sends-Escape), or the modifier parameter says so. |
| `AXON_MOD_CTRL` | A control byte decoded to a letter or symbol, or the modifier parameter says so. |

## Decoding

The kernel reads raw bytes from the terminal and decodes them in order.

### Single bytes

| Bytes | Event |
| --- | --- |
| `0x20`–`0x7E` | `AXON_KEY_CHAR`, that character, no mods. |
| `0x00` (`Ctrl-Space`, `Ctrl-@`) | `AXON_KEY_CHAR` `' '`, `AXON_MOD_CTRL`. |
| `0x08` (`Ctrl-H`), `0x7F` | `AXON_KEY_BACKSPACE`, no mods. |
| `0x09` (`Ctrl-I`) | `AXON_KEY_TAB`, no mods. |
| `0x0A` (`Ctrl-J`), `0x0D` (`Ctrl-M`) | `AXON_KEY_ENTER`, no mods. |
| other `0x01`–`0x1A` (`Ctrl-A` to `Ctrl-Z`) | `AXON_KEY_CHAR`, the lowercase letter, `AXON_MOD_CTRL`. `Ctrl-C` is `'c'`. |
| `0x1C`–`0x1F` | `AXON_KEY_CHAR` `'\'`, `']'`, `'^'`, `'_'`, `AXON_MOD_CTRL`. |
| `0x80` and up | UTF-8: `AXON_KEY_CHAR` with the codepoint, no mods. An invalid sequence gives U+FFFD. |

`Ctrl-H`, `Ctrl-I`, `Ctrl-J` and `Ctrl-M` send the same bytes as Backspace,
Tab and Enter, so they cannot be told apart from those keys.

### Escape sequences

| Bytes | Event |
| --- | --- |
| `ESC [ A` / `B` / `C` / `D` | Up, Down, Right, Left. |
| `ESC [ H`, `ESC [ F` | Home, End. |
| `ESC [ 1 ~`, `ESC [ 7 ~` | Home. |
| `ESC [ 4 ~`, `ESC [ 8 ~` | End. |
| `ESC [ 5 ~`, `ESC [ 6 ~` | Page up, Page down. |
| `ESC [ 3 ~` | Delete. |
| `ESC O A` / `B` / `C` / `D` / `H` / `F` | Up, Down, Right, Left, Home, End, no mods. |
| `ESC [` … `; M` + final | The same key with mods `M − 1` (low three bits): `M` = `2` Shift, `3` Alt, `5` Ctrl, `6` Shift and Ctrl, and so on. `ESC [ 1 ; 5 C` is Ctrl-Right. |
| any other complete `ESC [` sequence | Dropped: no event. This covers `F5` and up and Shift-Tab (`ESC [ Z`). |
| `ESC ESC` | `AXON_KEY_ESC`, `AXON_MOD_ALT`. |
| `ESC O` + another byte | `AXON_KEY_CHAR` `'O'`, `AXON_MOD_ALT`; the byte after it decodes on its own. So `F1` to `F4` sent as `ESC O P` to `ESC O S` arrive as Alt-`O` followed by `'P'` to `'S'`. |
| `ESC` + any other key | That key with `AXON_MOD_ALT` added: `ESC x` is `'x'` with Alt, `ESC 0x03` is `'c'` with Ctrl and Alt, `ESC 0x7F` is Backspace with Alt. |

### Incomplete input

A sequence cut off at the end of a read waits for more bytes. If nothing
follows within 25 ms:

- a lone `ESC` is `AXON_KEY_ESC` with no mods;
- an unfinished escape sequence becomes its second byte as `AXON_KEY_CHAR`
  with `AXON_MOD_ALT` (`ESC [` alone is `'['` with Alt), and any bytes after
  that decode on their own;
- `ESC` followed by an unfinished UTF-8 sequence is `AXON_KEY_ESC`, then
  U+FFFD;
- an unfinished UTF-8 sequence is one U+FFFD.

## Kernel bindings

The kernel binds one key itself: when no handler consumes `Ctrl-C`
(`AXON_KEY_CHAR`, codepoint `'c'`, mods exactly `AXON_MOD_CTRL`), it runs the
command `quit`. Every other binding belongs to plugins; the bundled motions
plugin binds `h`, `j`, `k`, `l` to the `cursor.*` commands and `q` to `quit`.
Nothing binds the arrow keys by default.
