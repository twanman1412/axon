+++
title = "Limitations and roadmap"
description = "What axon does not do yet, and the goals for each planned version."
weight = 70
+++

## Known limitations

These hold for the kernel and bundled plugins at ABI 0.1.

- **Read-only buffer.** The `buffer` service has no insert, delete or save.
  See the [buffer service](@/reference/buffer-service.md).
- **One buffer.** axon shows the one file named on the command line;
  `current()` always returns the same buffer id.
- **No line wrapping.** Long lines are clipped at the right edge of the main
  area, and there is no horizontal scrolling. A cursor past the right edge is
  not shown.
- **Tabs are 8 columns wide.** The width is fixed.
- **No grapheme clustering.** Each codepoint is measured on its own; zero-width
  codepoints such as combining marks are not drawn, and control characters
  show as `?`.
- **Function keys are not decoded.** `F5` and up, Insert and Shift-Tab produce
  no key event; `F1` to `F4` sent as `ESC O P` to `ESC O S` arrive as Alt-`O`
  followed by a letter. See [keys](@/reference/keys.md).
- **Some Ctrl keys are indistinguishable.** `Ctrl-H`, `Ctrl-I`, `Ctrl-J` and
  `Ctrl-M` arrive as Backspace, Tab, Enter and Enter, because the terminal
  sends the same bytes.
- **Escape waits 25 ms.** A lone `Esc` is reported once 25 ms pass with no
  byte following it. If a terminal sends the rest of an escape sequence
  later than that, the parts decode as separate keys.
- **No mouse input.**
- **No keymap configuration.** Key bindings live in plugin code; the bundled
  `motions` plugin binds `h` `j` `k` `l` and `q`.
- **No reloading.** Plugins and the config are loaded once, at startup.
- **Linux only.** axon is built and tested on Linux.

## Roadmap

{{<roadmap />}}

This list is the repository's
[`ROADMAP.md`](https://github.com/twanman1412/axon/blob/master/ROADMAP.md).
