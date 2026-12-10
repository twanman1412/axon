---
name: "axon — House Style"
description: "Information-dense, Swiss-technical house style for the axon terminal editor kernel documentation and repository README."
---

## Overview

The **axon** house style pairs Swiss editorial discipline with low-level systems clarity. Designed for C/Rust/Zig systems programmers reading API documentation and repository READMEs, it prioritizes information density without visual clutter: crisp 1px structural rules, tight monospace-anchored hierarchy, and a warm paper-and-ink palette (`#FFF8F6` surface, `#231914` ink) punctuated by burnt Signal Amber (`#903F00` / `#B45309`) and Phosphor Teal (`#006A63`).

The visual language is **Precision Chamfer**: flat tonal layering, 4px–6px corners, zero drop shadows, and 2px left-accent bars for callouts, ABI notes, and code blocks.

## Colors

The palette avoids generic dark-mode terminal clichés in favor of a high-legibility warm paper light theme as the default, paired with a deliberate dark mode for terminal-native reading.

- **Primary (Signal Amber):** Used for primary actions, active navigation indicators, kernel/API highlights, and focus rings.
- **Secondary (Phosphor Teal):** Used for plugin ecosystem badges, C-ABI stability tags, and secondary structural accents.
- **Neutrals & Surfaces:** Warm mineral neutrals (`#FFF8F6` to `#F2DFD6` in light mode; `#1B110C` to `#3E322C` in dark mode) create clear hierarchy between page canvas, code blocks, and callout containers.

```yaml
colors:
  brand-amber: "#B45309"
  brand-teal: "#0F766E"
  light:
    primary: "#903F00"
    on-primary: "#FFFFFF"
    primary-container: "#B45309"
    on-primary-container: "#FFF1EB"
    secondary: "#006A63"
    on-secondary: "#FFFFFF"
    secondary-container: "#99EFE5"
    on-secondary-container: "#006F67"
    tertiary: "#005998"
    on-tertiary: "#FFFFFF"
    tertiary-container: "#0072C0"
    on-tertiary-container: "#EEF3FF"
    error: "#BA1A1A"
    on-error: "#FFFFFF"
    error-container: "#FFDAD6"
    on-error-container: "#93000A"
    background: "#FFF8F6"
    on-background: "#231914"
    surface: "#FFF8F6"
    surface-dim: "#EAD6CD"
    surface-bright: "#FFF8F6"
    surface-container-lowest: "#FFFFFF"
    surface-container-low: "#FFF1EB"
    surface-container: "#FEEAE1"
    surface-container-high: "#F8E4DB"
    surface-container-highest: "#F2DFD6"
    on-surface: "#231914"
    surface-variant: "#FADDCE"
    on-surface-variant: "#564338"
    outline: "#897267"
    outline-variant: "#DDC1B3"
    inverse-surface: "#3A2E28"
    inverse-on-surface: "#FFEDE5"
    inverse-primary: "#FFB68E"
  dark:
    primary: "#FFB68E"
    on-primary: "#532200"
    primary-container: "#B45309"
    on-primary-container: "#FFF1EB"
    secondary: "#80D5CB"
    on-secondary: "#003733"
    secondary-container: "#007068"
    on-secondary-container: "#9AF0E5"
    tertiary: "#9FCAFF"
    on-tertiary: "#003259"
    tertiary-container: "#0072C0"
    on-tertiary-container: "#EEF3FF"
    error: "#FFB4AB"
    on-error: "#690005"
    error-container: "#93000A"
    on-error-container: "#FFDAD6"
    background: "#1B110C"
    on-background: "#F2DFD6"
    surface: "#1B110C"
    surface-dim: "#1B110C"
    surface-bright: "#433731"
    surface-container-lowest: "#150C08"
    surface-container-low: "#231914"
    surface-container: "#281D18"
    surface-container-high: "#332822"
    surface-container-highest: "#3E322C"
    on-surface: "#F2DFD6"
    surface-variant: "#564338"
    on-surface-variant: "#DDC1B3"
    outline: "#A48C7F"
    outline-variant: "#564338"
    inverse-surface: "#F2DFD6"
    inverse-on-surface: "#3A2E28"
    inverse-primary: "#9B4500"
```

## Typography

A disciplined single-superfamily pairing: **IBM Plex Sans** for prose, headings, and navigation, paired with **IBM Plex Mono** for C ABI signatures, `.so` plugin examples, CLI flags, and version badges. Tight tracking on display headings (`-0.02em`) keeps technical titles compact, while generous line height (`1.55`) on body copy supports sustained reading in dense reference pages.

```yaml
typography:
  display-lg:
    fontFamily: "IBM Plex Sans"
    fontSize: 44px
    fontWeight: 700
    lineHeight: 48px
    letterSpacing: -0.8px
  display-lg-mobile:
    fontFamily: "IBM Plex Sans"
    fontSize: 30px
    fontWeight: 700
    lineHeight: 36px
    letterSpacing: -0.5px
  headline-lg:
    fontFamily: "IBM Plex Sans"
    fontSize: 34px
    fontWeight: 600
    lineHeight: 40px
    letterSpacing: -0.5px
  headline-lg-mobile:
    fontFamily: "IBM Plex Sans"
    fontSize: 24px
    fontWeight: 600
    lineHeight: 30px
    letterSpacing: -0.3px
  headline-md:
    fontFamily: "IBM Plex Sans"
    fontSize: 22px
    fontWeight: 600
    lineHeight: 28px
    letterSpacing: -0.2px
  title-md:
    fontFamily: "IBM Plex Sans"
    fontSize: 16px
    fontWeight: 600
    lineHeight: 22px
    letterSpacing: 0px
  body-md:
    fontFamily: "IBM Plex Sans"
    fontSize: 15px
    fontWeight: 400
    lineHeight: 23px
    letterSpacing: 0px
  body-sm:
    fontFamily: "IBM Plex Sans"
    fontSize: 13px
    fontWeight: 400
    lineHeight: 19px
    letterSpacing: 0px
  label-lg:
    fontFamily: "IBM Plex Sans"
    fontSize: 13px
    fontWeight: 600
    lineHeight: 18px
    letterSpacing: 0.2px
  label-sm:
    fontFamily: "IBM Plex Mono"
    fontSize: 11px
    fontWeight: 500
    lineHeight: 16px
    letterSpacing: 0.3px
  code-md:
    fontFamily: "IBM Plex Mono"
    fontSize: 13px
    fontWeight: 400
    lineHeight: 20px
    letterSpacing: 0px
  code-sm:
    fontFamily: "IBM Plex Mono"
    fontSize: 12px
    fontWeight: 500
    lineHeight: 17px
    letterSpacing: 0px
```

## Layout & Spacing

Documentation pages use a **Fixed-Max-Width Technical Grid** (`max-width: 1280px`) with three zones on desktop: a compact 240px left navigation rail, a 72ch primary content column, and an optional 220px right-hand "On this page" / ABI symbol index. Repository README blocks target a single-column `860px` container.

Spacing follows a strict **4px base unit** with compact internal component padding (`8px`–`12px`) and restrained vertical section rhythm (`32px`–`48px`) to preserve high information density.

```yaml
spacing:
  gutter-xs: 4px
  gutter-sm: 8px
  gutter-md: 16px
  gutter-lg: 24px
  gutter-xl: 32px
  section: 48px
  page-margin: 24px
```

## Elevation & Depth

Hierarchy is conveyed through **tonal surface steps and 1px hairline borders** (`outline-variant`), never drop shadows. Interactive cards, code blocks, and API tables sit on `surface-container-lowest` (`#FFFFFF`) or `surface-container-low` (`#FFF1EB`) with crisp `1px` borders. Callouts and note blocks use a `2px` solid left border (`primary` or `secondary`) to anchor attention without adding visual weight.

## Shapes

**Precision Chamfer** geometry keeps corners tight and mechanical: `4px` on badges, inline code chips, and inputs; `6px` default on buttons, tabs, and code blocks; `8px` on documentation cards and tables; and `9999px` reserved strictly for status dots.

```yaml
rounded:
  sm: 4px
  DEFAULT: 6px
  md: 8px
  lg: 12px
  full: 9999px
```

## Motion & Micro-interaction

Motion is crisp, immediate, and strictly functional—mirroring a terminal editor that responds in sub-millisecond frames. Hover and focus transitions resolve in `100ms`, tab/panel switches in `180ms`, and nothing loops or animates for decoration. All transitions respect `prefers-reduced-motion`.

```yaml
motion:
  state-change:
    duration: 100ms
    delay: 0ms
    timingFunction: ease-out
  surface-enter:
    duration: 180ms
    delay: 0ms
    timingFunction: cubic-bezier(0.2, 0, 0, 1)
  surface-exit:
    duration: 140ms
    delay: 0ms
    timingFunction: cubic-bezier(0.3, 0, 1, 1)
```

## Voice & Content Strategy

- **Tone:** Terse, direct, and engineering-first. Lead with what the kernel does and what the C ABI guarantees; skip marketing fluff.
- **Capitalisation:** Sentence case for all headings, navigation items, table headers, and buttons. Use lowercase `axon` when referring to the binary or project name.
- **Terminology:** Maintain strict consistency: **kernel** (the core C executable), **plugin** (a compiled `.so` shared library), **C ABI** (the stable versioned interface), and **host** (kernel-provided callbacks).
- **Code & Labels:** Button labels name the exact action (`Copy C header`, `View ABI v1`, `Build from source`). Status and version badges use `IBM Plex Mono` (`ABI v1.0`, `C11`, `.so`).

## Components

Component kinds and their variants:

- **Badge** — `badge-numeric`, `badge-dot`
- **Button** — `button-primary`, `button-icon`, `button-with-icon`
- **Card** — `card-elevated`, `card-action`, `card-interactive`, `card-interactive-2`
- **Table** — `table-standard`, `table-interactive`, `table-selectable`
- **Tabs** — `tabs-horizontal`, `tabs-with-icon`
- **Typography** — `typography-display`, `typography-body`, `typography-label`
