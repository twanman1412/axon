+++
title = "axon"
description = "A terminal editor kernel where everything is a plugin."
sort_by = "weight"
+++

<img class="home-logo logo-light" src="/img/logo.svg" alt="axon logo" width="96" height="96">
<img class="home-logo logo-dark" src="/img/logo-dark.svg" alt="axon logo" width="96" height="96">

{{<badge text="ABI v0.1" />}} {{<badge text="C23" />}} {{<badge text=".so" />}}

axon is a terminal editor that should feel like the end of your nerves:
completely yours and blazingly fast. The kernel does one thing: show the file
you gave it and load your plugins. Everything else is a plugin: cursor
movement, Vim motions, tabs, LSP, syntax highlighting, status lines.

The plugin API is the real product. It is a versioned C ABI, so a plugin is a
shared object in any language that can export a C symbol. Once released it
changes minimally and is properly versioned.

## Quick start

```sh
cmake -B build && cmake --build build
./build/axon --plugin-dir build/plugins FILE
# h j k l move, q quits, Ctrl-C quits unless a plugin consumes it
```

{% <cards> %}
{% <card title="Getting started" href="@/getting-started.md"> %}Build axon, load the bundled plugins and open a file.{% </card> %}
{% <card title="Plugins" href="@/plugins/_index.md"> %}Write a plugin against the C ABI.{% </card> %}
{% <card title="Architecture" href="@/architecture.md"> %}How the kernel loads plugins and routes services, commands and events.{% </card> %}
{% </cards> %}
