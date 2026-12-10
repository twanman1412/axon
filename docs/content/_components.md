+++
title = "Components"
description = "Every component the docs use, in one place. Draft: not built or listed."
draft = true
weight = 999
+++

A badge inline: {{<badge text="ABI v0.1" />}} and another {{<badge text="stable" />}}.

## Callouts

{% <callout kind="note" title="Note"> %}
A note uses the `secondary` accent. It can hold **Markdown**, a [link](https://github.com/twanman1412/axon) and code.
{% </callout> %}

{% <callout kind="abi" title="ABI"> %}
An ABI note uses the `primary` accent.

```c
struct axon_plugin_desc d = { .size = sizeof d };
```
{% </callout> %}

{% <callout kind="warning" title="Warning"> %}
A warning also uses the `primary` accent.
{% </callout> %}

## Highlighting

```c
/* a comment */
static const char *name = "hello";
static int answer(void) { return 42; }
```

## Tabs

{% <tabs> %}
{% <tab label="C"> %}
```c
int main(void) { return 0; }
```
{% </tab> %}
{% <tab label="C++"> %}
```cpp
int main() { return 0; }
```
{% </tab> %}
{% </tabs> %}

## Cards

{% <cards> %}
{% <card title="Components" href="@/_components.md"> %}This page, as a link card.{% </card> %}
{% <card title="GitHub" href="https://github.com/twanman1412/axon"> %}The repository.{% </card> %}
{% </cards> %}

## Example

{{<example path="hello/hello.c" lang="c" />}}
