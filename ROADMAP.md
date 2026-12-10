Goals per planned version. No dates.

- **0.1 — kernel** (done): plugin loader, services/commands/events, regions,
  renderer, read-only buffer; cursor, motions, statusline plugins.
- **0.2 — editing**: buffer edit API (insert/delete/save), insert mode,
  undo as a plugin wrapping the edit service.
- **0.3 — keymaps & command line**: keymap plugin with config-driven
  bindings, a `:` command-line plugin, F-keys decoded.
- **0.4 — buffers & layout**: multiple buffers, tabs, splits.
- **0.5 — presentation**: syntax highlighting and line numbers as view
  wrappers, line wrapping.
- **0.6 — language tooling**: LSP plugin on the fd/timer/post loop.
- **1.0 — ABI freeze**: stability promise, ABI snapshot check in CI,
  packaging.
