#!/usr/bin/env python3
"""Check the built docs site.

Usage: python3 docs/tools/check_site.py [--drafts] [--readme README.md] <public_dir>

Without --drafts, only CHECKS run (the normal `zola build` output). With
--drafts, DRAFT_CHECKS also run; they need the draft page content/_components.md,
so build with `zola build --drafts --output-dir <dir>` first.

Every check is a function taking the public dir (a Path) and returning a list
of failure messages; register new checks by appending them to CHECKS.
Prints one line per check (PASS/FAIL) and exits 1 if any check failed.
"""
import html as htmllib
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DESIGN = ROOT / "DESIGN.md"
DOMAIN = "axon.twankuipers.nl"
ORIGIN = "https://" + DOMAIN
INTERNAL_WORD = "super" + "powers"


# ---------------------------------------------------------------- helpers

def html_files(pub):
    return sorted(pub.rglob("*.html"))


def css_text(pub):
    return "\n".join(p.read_text(errors="replace") for p in sorted(pub.rglob("*.css")))


def norm(s):
    """Collapse whitespace so compiled/minified CSS compares predictably."""
    return re.sub(r"\s+", " ", s)


def strip_comments(css):
    return re.sub(r"/\*.*?\*/", "", css, flags=re.S)


def css_rules(css, media=""):
    """Yield (media, selector, body) for every style rule, descending into @media."""
    css = strip_comments(css)
    i, n = 0, len(css)
    while i < n:
        j = css.find("{", i)
        if j < 0:
            return
        head = css[i:j].strip()
        depth, k = 1, j + 1
        while k < n and depth:
            depth += {"{": 1, "}": -1}.get(css[k], 0)
            k += 1
        body = css[j + 1:k - 1]
        head = head.rsplit(";", 1)[-1].strip()  # drop stray @charset/@import before the rule
        if head.startswith("@media"):
            yield from css_rules(body, norm(head))
        elif not head.startswith("@"):
            yield media, norm(head), body
        i = k


def custom_props(body):
    return {m.group(1): m.group(2).strip() for m in re.finditer(r"--([\w-]+)\s*:\s*([^;]+)", body)}


def design_colors():
    """Parse the `colors:` yaml block of DESIGN.md -> {"": {...}, "light": {...}, "dark": {...}}."""
    text = DESIGN.read_text()
    for block in re.findall(r"```yaml\n(.*?)```", text, flags=re.S):
        if not block.startswith("colors:"):
            continue
        out, group = {"": {}}, ""
        for line in block.splitlines()[1:]:
            m = re.match(r"^( +)([\w-]+):\s*(\"(#[0-9A-Fa-f]{6})\")?\s*$", line)
            if not m:
                continue
            indent, key, _, hexv = m.groups()
            if hexv is None:
                group = key
                out[group] = {}
            else:
                out[group if len(indent) > 2 else ""][key] = hexv.upper()
        return out
    raise SystemExit("DESIGN.md has no colors yaml block")


# ---------------------------------------------------------------- checks

def cname(pub):
    p = pub / "CNAME"
    if not p.is_file():
        return ["public/CNAME missing"]
    got = p.read_text()
    return [] if got.strip() == DOMAIN and got.rstrip("\n") == DOMAIN else [f"CNAME is {got!r}"]


def icons_linked(pub):
    p = pub / "index.html"
    if not p.is_file():
        return ["index.html missing"]
    s = p.read_text()
    links = re.findall(r"<link\b[^>]*>", s)
    want = ["/favicon.svg", "/favicon.ico", "/apple-touch-icon.png", "/site.webmanifest"]
    return [f"index.html does not link {w}" for w in want
            if not any(re.search(r'href="[^"]*' + re.escape(w) + '"', l) for l in links)]


def theme_boot(pub):
    fails = []
    pages = html_files(pub)
    if not (pub / "index.html").is_file():
        fails.append("index.html missing")
    for p in pages:
        s = p.read_text()
        css = re.search(r'<link\b[^>]*rel="?stylesheet', s)
        if not css:
            continue
        boot = None
        for m in re.finditer(r"<script\b([^>]*)>(.*?)</script>", s, flags=re.S):
            if "src=" not in m.group(1) and "data-theme" in m.group(2):
                boot = m
                break
        rel = p.relative_to(pub)
        if boot is None:
            fails.append(f"{rel}: no inline theme boot script")
        elif boot.start() > css.start():
            fails.append(f"{rel}: theme boot script comes after the first stylesheet")
    c = norm(css_text(pub))
    if not re.search(r"prefers-color-scheme\s*:\s*dark", c):
        fails.append("CSS lacks prefers-color-scheme: dark")
    if not re.search(r"\[data-theme=['\"]?dark['\"]?\]", c):
        fails.append('CSS lacks [data-theme="dark"]')
    return fails


def _external(url):
    u = url.strip().strip("'\"")
    if re.match(r"^(https?:)?//", u, flags=re.I):
        return not re.match(r"^(https?:)?//" + re.escape(DOMAIN) + r"(/|$)", u, flags=re.I)
    return False


def no_external(pub):
    fails = []
    for p in html_files(pub):
        s = p.read_text()
        rel = p.relative_to(pub)
        for tag in re.findall(r"<link\b[^>]*>", s):
            m = re.search(r'href="([^"]*)"', tag)
            if m and _external(m.group(1)):
                fails.append(f"{rel}: external <link> {m.group(1)}")
        for m in re.finditer(r'<script\b[^>]*\bsrc="([^"]*)"', s):
            if _external(m.group(1)):
                fails.append(f"{rel}: external <script> {m.group(1)}")
    css = strip_comments(css_text(pub))
    for m in re.finditer(r"url\(([^)]*)\)", css):
        if _external(m.group(1)):
            fails.append(f"CSS: external url({m.group(1)})")
    for m in re.finditer(r"@import\s+([^;]+);", css):
        if _external(m.group(1).replace("url(", "").rstrip(")")):
            fails.append(f"CSS: external @import {m.group(1)}")
    return fails


def fonts_local(pub):
    fails = []
    css = strip_comments(css_text(pub))
    faces = re.findall(r"@font-face\s*\{([^}]*)\}", css)
    if not faces:
        fails.append("no @font-face rules")
    for f in faces:
        urls = [u.strip().strip("'\"") for u in re.findall(r"url\(([^)]*)\)", f)]
        if not urls:
            fails.append("@font-face without url()")
        for u in urls:
            if not u.startswith("/fonts/"):
                fails.append(f"@font-face url {u} not under /fonts/")
            elif not (pub / u.lstrip("/")).is_file():
                fails.append(f"@font-face url {u} missing from public")
            if not u.endswith(".woff2"):
                fails.append(f"@font-face url {u} is not woff2")
    if not (pub / "fonts" / "OFL.txt").is_file():
        fails.append("fonts/OFL.txt missing")
    return fails


def responsive(pub):
    fails = []
    p = pub / "index.html"
    if not p.is_file() or not re.search(r'<details\b[^>]*class="[^"]*\bnav-toggle\b', p.read_text()):
        fails.append('index.html has no <details class="nav-toggle"> menu')
    ok = any(re.search(r"(^|[\s,>])pre($|[\s,.:\[])", sel) and re.search(r"overflow-x\s*:\s*auto", body)
             for _, sel, body in css_rules(css_text(pub)))
    if not ok:
        fails.append("no CSS rule gives pre overflow-x: auto")
    return fails


def no_internal_refs(pub):
    word = INTERNAL_WORD.encode()
    return [f"{p.relative_to(pub)} mentions the internal docs dir"
            for p in sorted(pub.rglob("*")) if p.is_file() and word in p.read_bytes().lower()]


def tokens(pub):
    fails = []
    want = design_colors()
    light = dict(want[""], **want["light"])
    dark = want["dark"]
    rules = list(css_rules(css_text(pub)))

    def props_where(pred):
        out = {}
        for media, sel, body in rules:
            if pred(media, [s.strip() for s in sel.split(",")]):
                out.update({k: v.upper() for k, v in custom_props(body).items()})
        return out

    def compare(label, got, exp):
        for k, v in exp.items():
            if k not in got:
                fails.append(f"{label}: --{k} not defined")
            elif got[k] != v:
                fails.append(f"{label}: --{k} is {got[k]}, want {v}")

    dark_sel = re.compile(r"\[data-theme=['\"]?dark['\"]?\]$")
    is_dark_media = lambda m: re.search(r"prefers-color-scheme\s*:\s*dark", m) is not None
    compare(":root", props_where(lambda m, sels: not m and ":root" in sels), light)
    compare('[data-theme="dark"]',
            props_where(lambda m, sels: not m and any(dark_sel.search(s) for s in sels)), dark)
    compare("@media (prefers-color-scheme: dark)",
            props_where(lambda m, sels: is_dark_media(m) and any(s.startswith(":root") for s in sels)), dark)
    return fails


# ---------------------------------------------------------------- components

REPO_BLOB = "https://github.com/twanman1412/axon/blob/master/examples/"


def page_html(pub, rel):
    p = pub / rel
    return p.read_text() if p.is_file() else None


def components(pub):
    """Draft page has one rendered instance of each component with the expected classes."""
    src = page_html(pub, "components/index.html")
    if src is None:
        return ["components/index.html missing (build with --drafts)"]
    fails = []

    def need(label, pattern, n=1):
        got = len(re.findall(pattern, src))
        if got < n:
            fails.append(f"{label}: found {got}, want at least {n} ({pattern})")

    for kind in ("note", "abi", "warning"):
        need(f"callout {kind}", rf'class="callout callout-{kind}"')
    need("callout title", r'class="callout-title"')
    need("badge", r'<span class="badge">ABI v0\.1</span>')
    need("tabs", r'class="tabs"')
    need("tab panels", r'class="tab-panel"[^>]*data-label="C\+\+"')
    need("tab panels", r'class="tab-panel"[^>]*data-label="C"')
    need("cards", r'class="cards"')
    need("card links", r'<a class="card" href="[^"]+">', 2)
    need("card title", r'class="card-title"')
    need("example figure", r'<figure class="example" data-path="hello/hello\.c"')
    need("example caption link",
         rf'<figcaption[^>]*>.*?<a href="{re.escape(REPO_BLOB)}hello/hello\.c"', 1)
    return fails


def pre_text(block):
    return htmllib.unescape(re.sub(r"<[^>]+>", "", block))


def examples_verbatim(pub):
    """Text of every example block equals the referenced examples/ file (one trailing newline aside)."""
    fails, seen = [], 0
    for page in html_files(pub):
        for m in re.finditer(r'<figure class="example" data-path="([^"]+)".*?</figure>',
                             page.read_text(), flags=re.S):
            seen += 1
            rel = m.group(1)
            pre = re.search(r"<pre.*?</pre>", m.group(0), flags=re.S)
            src = ROOT / "examples" / rel
            if not pre:
                fails.append(f"{page.name}: example {rel} has no <pre>")
            elif not src.is_file():
                fails.append(f"example {rel}: no such file under examples/")
            elif pre_text(pre.group(0)).rstrip("\n") != src.read_text().rstrip("\n"):
                fails.append(f"example {rel}: rendered text differs from the file")
    if not seen:
        fails.append("no example blocks found")
    return fails


def code_tokens(pub):
    """Highlighted code carries light-dark(light, dark) palette pairs for keyword/type/string/comment."""
    colors = design_colors()
    light = dict(colors[""], **colors["light"])
    dark = colors["dark"]
    src = page_html(pub, "components/index.html")
    if src is None:
        return ["components/index.html missing (build with --drafts)"]
    pairs = {(a.upper(), b.upper())
             for a, b in re.findall(r"light-dark\(\s*(#[0-9A-Fa-f]{6})\s*,\s*(#[0-9A-Fa-f]{6})\s*\)", src)}
    fails = []
    for role, key, dkeys in (("keyword", "primary", ["primary"]),
                             ("type", "secondary", ["secondary"]),
                             ("string", "tertiary", ["tertiary"]),
                             ("comment", "on-surface-variant", ["on-surface-variant", "outline"])):
        wants = [(light[key], dark[d]) for d in dkeys]
        if not any(w in pairs for w in wants):
            fails.append(f"{role}: no light-dark pair {wants} in highlighted code")
    return fails


def copy_button(pub):
    """copy.js is loaded on every page and creates buttons labelled "Copy code"."""
    fails = []
    js = pub / "js" / "copy.js"
    if not js.is_file():
        return ["js/copy.js missing"]
    if 'aria-label' not in js.read_text() or "Copy code" not in js.read_text():
        fails.append('copy.js does not set aria-label="Copy code"')
    for page in html_files(pub):
        t = page.read_text()
        if "<head" in t and not re.search(r'<script[^>]+src="[^"]*js/copy\.js', t):
            fails.append(f"{page.relative_to(pub)}: copy.js not referenced")
    return fails


def search(pub):
    """Search index is emitted, and only search.js (on focus) ever loads it or elasticlunr."""
    fails = []
    for f in ("search_index.en.js", "js/search.js", "js/elasticlunr.min.js"):
        if not (pub / f).is_file():
            fails.append(f"{f} missing")
    if fails:
        return fails
    js = (pub / "js" / "search.js").read_text()
    if "focus" not in js or "search_index" not in js or "elasticlunr" not in js:
        fails.append("search.js must load elasticlunr and the index on focus")
    if "MIT" not in (pub / "js" / "elasticlunr.min.js").read_text()[:600]:
        fails.append("elasticlunr.min.js lacks its licence header")
    for page in html_files(pub):
        t = page.read_text()
        for src in re.findall(r"<script[^>]+src=\"([^\"]+)\"", t):
            if "search_index" in src or "elasticlunr" in src:
                fails.append(f"{page.relative_to(pub)}: loads {src} eagerly")
        if "<head" in t and "js/search.js" not in t:
            fails.append(f"{page.relative_to(pub)}: search.js not referenced")
    return fails


# ---------------------------------------------------------------- content

IDENT = re.compile(r"\b(axon_[a-z0-9_]+|AXON_[A-Z0-9_]+)\b")
IDENT_ALLOW = {"axon_plugin"}  # the descriptor symbol the loader dlsym()s


def known_identifiers():
    """Identifiers declared in the public headers, the service headers and the examples."""
    files = sorted((ROOT / "include" / "axon").glob("*.h"))
    files += [ROOT / "plugins" / "cursor" / "cursor.h", ROOT / "plugins" / "mode" / "mode.h"]
    files += sorted(p for p in (ROOT / "examples").rglob("*") if p.is_file())
    known = set(IDENT_ALLOW)
    for f in files:
        known.update(IDENT.findall(f.read_text(errors="replace")))
    return known


def ids_exist(pub):
    """Every axon_*/AXON_* identifier inside <code>/<pre> exists in the headers or examples."""
    known = known_identifiers()
    fails = []
    for page in html_files(pub):
        src = page.read_text()
        seen = set()
        for m in re.finditer(r"<(code|pre)\b[^>]*>(.*?)</\1>", src, flags=re.S):
            seen.update(IDENT.findall(pre_text(m.group(2))))
        for ident in sorted(seen - known):
            fails.append(f"{page.relative_to(pub)}: unknown identifier {ident} "
                         "(not in include/axon/*.h, plugins/{cursor,mode}/*.h service headers or examples/)")
    return fails


def cli_exact(pub):
    """The command-line page states the real usage line and the exit codes of src/kernel.c."""
    src = page_html(pub, "using/command-line/index.html")
    if src is None:
        return ["using/command-line/index.html missing"]
    text = pre_text(src)
    fails = []
    if "axon [--plugin-dir DIR] [--version] [FILE]" not in text:
        fails.append("usage line 'axon [--plugin-dir DIR] [--version] [FILE]' not found")
    for code in ("0", "1", "2"):
        if not re.search(r"<td[^>]*>\s*<code>" + code + r"</code>\s*</td>", src):
            fails.append(f"exit code {code} not listed in a table cell")
    return fails


def home(pub):
    """Home page links its three cards to getting started, plugins and architecture."""
    src = page_html(pub, "index.html")
    if src is None:
        return ["index.html missing"]
    block = src[src.find('class="cards"'):] if 'class="cards"' in src else ""
    hrefs = re.findall(r'<a class="card" href="([^"]+)"', block)
    paths = [re.sub(r"^https?://[^/]+", "", h) for h in hrefs]
    fails = []
    for want in ("/getting-started/", "/plugins/", "/architecture/"):
        if want not in paths:
            fails.append(f"home has no card linking {want} (cards: {paths})")
    if len(hrefs) != 3:
        fails.append(f"home has {len(hrefs)} cards, want 3")
    return fails


PLUGIN_PAGES = ["", "first-plugin", "anatomy", "services", "commands-and-events",
                "regions-and-drawing", "main-loop", "config-and-logging", "cpp", "versioning"]
# Verified against examples/hello/hello.c with the public headers in ./include.
OOT_BUILD = "cc -std=c23 -shared -fPIC -fvisibility=hidden -I include hello.c -o hello.so"


def plugins_pages(pub):
    """The plugin guide: the section page and its nine pages are built, each with code."""
    fails = []
    for slug in PLUGIN_PAGES:
        rel = f"plugins/{slug}/index.html" if slug else "plugins/index.html"
        src = page_html(pub, rel)
        if src is None:
            fails.append(f"{rel} missing")
        elif not re.search(r"<pre\b", src):
            fails.append(f"{rel} has no <pre> block")
    return fails


def first_plugin_build(pub):
    """The first-plugin page carries the out-of-tree compile line that was run against hello.c."""
    src = page_html(pub, "plugins/first-plugin/index.html")
    if src is None:
        return ["plugins/first-plugin/index.html missing"]
    return [] if OOT_BUILD in pre_text(src) else [f"compile line {OOT_BUILD!r} not found"]


def cpp_page(pub):
    """The C++ page explains that AXON_PLUGIN supplies the extern "C" linkage."""
    src = page_html(pub, "plugins/cpp/index.html")
    if src is None:
        return ["plugins/cpp/index.html missing"]
    text = pre_text(src)
    return [f"C++ page does not mention {w}" for w in ('extern "C"', "AXON_PLUGIN") if w not in text]


# ---------------------------------------------------------------- reference

AXON_H = ROOT / "include" / "axon" / "axon.h"
SERVICE_HEADERS = {  # reference page slug -> (header, struct)
    "buffer-service": (ROOT / "include" / "axon" / "buffer.h", "axon_buffer_v1"),
    "view-service": (ROOT / "include" / "axon" / "view.h", "axon_view_v1"),
    "cursor-service": (ROOT / "plugins" / "cursor" / "cursor.h", "axon_cursor_v1"),
}


def c_strip_comments(src):
    return re.sub(r"/\*.*?\*/", " ", src, flags=re.S)


def ws(s):
    return re.sub(r"\s+", " ", s).strip()


def struct_body(path, name):
    """Body of `struct NAME { ... };` in a header, comments removed."""
    src = c_strip_comments(path.read_text())
    m = re.search(r"\bstruct\s+" + re.escape(name) + r"\s*\{", src)
    if not m:
        raise SystemExit(f"{path.name}: struct {name} not found")
    depth, i = 1, m.end()
    while depth:
        depth += {"{": 1, "}": -1}.get(src[i], 0)
        i += 1
    return src[m.end():i - 1]


def struct_members(path, name):
    """[(member, declaration, is_function_pointer)] of a struct, in order.

    A declaration ends at a top-level `;`. A function-pointer member is
    `RET (*NAME)(PARAMS) [ATTR];`; any other declaration is `TYPE A[, B...];`
    and yields one entry per declarator. Declarations come back
    whitespace-normalised, with the `;`, as they read in the header."""
    body = struct_body(path, name)
    decls, depth, cur = [], 0, ""
    for ch in body:
        cur += ch
        depth += {"(": 1, ")": -1}.get(ch, 0)
        if ch == ";" and depth == 0:
            decls.append(ws(cur))
            cur = ""
    if ws(cur):
        raise SystemExit(f"{path.name}: struct {name}: trailing text {ws(cur)!r}")
    out = []
    for d in decls:
        fp = re.match(r"^[^()]*\(\s*\*\s*(\w+)\s*\)\s*\(", d)
        if fp:
            out.append((fp.group(1), d, True))
            continue
        m = re.match(r"^(.*?\b\w+\b[\s*]*?)\s*(\w+(?:\s*,\s*\**\s*\w+)*)\s*;$", d)
        if not m or "(" in d:
            raise SystemExit(f"{path.name}: struct {name}: cannot parse {d!r}")
        for n in m.group(2).split(","):
            out.append((n.strip().lstrip("*").strip(), d, False))
    return out


def page_ids(src):
    return set(re.findall(r'\bid="([^"]+)"', src))


def code_texts(src):
    """Text of every <code>/<pre> element, whitespace-normalised."""
    return [ws(pre_text(m.group(2))) for m in re.finditer(r"<(code|pre)\b[^>]*>(.*?)</\1>", src, flags=re.S)]


def ref_page(pub, slug):
    return page_html(pub, f"reference/{slug}/index.html")


def members_on_page(pub, slug, members, label):
    """Each function member has an element id equal to its name, and its
    declaration appears verbatim (whitespace aside) in the page's code."""
    src = ref_page(pub, slug)
    if src is None:
        return [f"reference/{slug}/index.html missing"]
    ids, code = page_ids(src), " \n ".join(code_texts(src))
    fails = []
    for name, decl, is_fn in members:
        if is_fn and name not in ids:
            fails.append(f"{label}: no element with id=\"{name}\" on reference/{slug}")
        if decl not in code:
            fails.append(f"{label}: declaration of {name} not verbatim on reference/{slug}: {decl}")
    return fails


def host_api_complete(pub):
    """Every function-pointer member of struct axon_host has an anchor on host-api, with its
    declaration copied verbatim."""
    members = struct_members(AXON_H, "axon_host")
    fns = [m for m in members if m[2]]
    data = [m[0] for m in members if not m[2]]
    fails = []
    # guard against a parser that silently finds nothing
    if len(fns) < 20 or data != ["size", "abi_major", "abi_minor", "plugin"]:
        fails.append(f"parsed struct axon_host implausibly: {len(fns)} functions, data {data}")
    return fails + members_on_page(pub, "host-api", members, "axon_host")


def services_complete(pub):
    """Every member of axon_buffer_v1, axon_view_v1 and axon_cursor_v1 is on its service page."""
    fails = []
    for slug, (hdr, struct) in SERVICE_HEADERS.items():
        members = struct_members(hdr, struct)
        nfn = sum(1 for m in members if m[2])
        if not members or members[0][0] != "size" or members[0][2] or nfn < 3:
            fails.append(f"parsed struct {struct} implausibly: {[m[0] for m in members]}")
        fails += members_on_page(pub, slug, members, struct)
    return fails


def enum_names(prefix):
    src = c_strip_comments(AXON_H.read_text())
    return sorted(set(re.findall(r"\b(" + prefix + r"[A-Z0-9_]+)\s*(?:=|,|\})", src)))


def keys_complete(pub):
    """Every AXON_KEY_* and AXON_MOD_* constant is on the keys page."""
    keys, mods = enum_names("AXON_KEY_"), enum_names("AXON_MOD_")
    fails = []
    if len(keys) < 14 or len(mods) != 3:
        fails.append(f"parsed implausibly: {len(keys)} AXON_KEY_*, {len(mods)} AXON_MOD_*")
    src = ref_page(pub, "keys")
    if src is None:
        return fails + ["reference/keys/index.html missing"]
    code = set(code_texts(src))
    fails += [f"{n} not in a <code> on reference/keys" for n in keys + mods if n not in code]
    return fails


def event_defs():
    """[(constant, event name, payload type)] from axon.h and cursor.h."""
    out = []
    for path in (AXON_H, SERVICE_HEADERS["cursor-service"][0]):
        for m in re.finditer(r'#define\s+(AXON_(?:\w+_)?EVENT_\w+)\s+"([^"]+)"\s*/\*\s*(.*?)\s*\*/',
                             path.read_text()):
            payload = re.sub(r"^payload:?\s*", "", m.group(3))
            out.append((m.group(1), m.group(2), payload))
    return out


def events_complete(pub):
    """Every AXON_EVENT_* and AXON_CURSOR_EVENT_MOVED is in a table row on the events page
    together with its event name and payload type."""
    defs = event_defs()
    names = [d[0] for d in defs]
    fails = []
    if len([n for n in names if n.startswith("AXON_EVENT_")]) < 5 or "AXON_CURSOR_EVENT_MOVED" not in names:
        fails.append(f"parsed events implausibly: {names}")
    src = ref_page(pub, "events")
    if src is None:
        return fails + ["reference/events/index.html missing"]
    rows = [set(code_texts(r)) for r in re.findall(r"<tr\b.*?</tr>", src, flags=re.S)]
    for const, name, payload in defs:
        if not any({const, name, payload} <= r for r in rows):
            fails.append(f"no row on reference/events with <code>{const}</code>, "
                         f"<code>{name}</code> and <code>{payload}</code>")
    return fails


def diag_formats():
    """Format strings of every diag_add call in src/ and plugins/."""
    fmts = set()
    for path in sorted((ROOT / "src").glob("*.c")) + sorted((ROOT / "plugins").rglob("*.c")):
        for m in re.finditer(r'\bdiag_add\(\s*"((?:[^"\\]|\\.)*)"', path.read_text()):
            fmts.add(m.group(1))
    return sorted(fmts)


def diagnostics_complete(pub):
    """The diagnostics reference lists every diag_add message, and nothing else, as the first
    cell of a table row; using/diagnostics links to it."""
    fmts = diag_formats()
    fails = []
    if len(fmts) < 12:
        fails.append(f"parsed {len(fmts)} diag_add formats, want at least 12")
    src = ref_page(pub, "diagnostics")
    if src is None:
        return fails + ["reference/diagnostics/index.html missing"]
    cells = [ws(pre_text(c)) for c in
             re.findall(r"<tr>\s*<td[^>]*>\s*<code>(.*?)</code>\s*</td>", src, flags=re.S)]
    pats = {f: re.compile("^" + re.sub(r"%(?:z?[sud])", ".+", re.escape(f)) + "$") for f in fmts}
    for f, p in pats.items():
        if not any(p.match(c) for c in cells):
            fails.append(f"diag_add({f!r}) not listed on reference/diagnostics")
    for c in cells:
        if not any(p.match(c) for p in pats.values()):
            fails.append(f"reference/diagnostics lists {c!r}, which no diag_add produces")
    using = page_html(pub, "using/diagnostics/index.html")
    if using is None or not re.search(r'href="[^"]*/reference/diagnostics/"', using):
        fails.append("using/diagnostics does not link to reference/diagnostics")
    return fails


# ---------------------------------------------------------------- architecture, FAQ, roadmap

ROADMAP = ROOT / "ROADMAP.md"
CONTENT = ROOT / "docs" / "content"


def headings(src, levels="23"):
    """Text of every <hN> heading (N in levels), tags stripped and whitespace-normalised."""
    return [ws(pre_text(m.group(2)))
            for m in re.finditer(rf"<h([{levels}])\b[^>]*>(.*?)</h\1>", src, flags=re.S)]


def md_list_items(md):
    """Text of each top-level `- ` item of a Markdown list, inline markup removed."""
    items, cur = [], None
    for line in md.splitlines():
        if line.startswith("- "):
            if cur is not None:
                items.append(cur)
            cur = line[2:]
        elif cur is not None and line.startswith("  ") and line.strip():
            cur += " " + line.strip()
        elif cur is not None:
            items.append(cur)
            cur = None
    if cur is not None:
        items.append(cur)
    return [ws(re.sub(r"\*\*|`", "", i)) for i in items]


def roadmap_single_source(pub):
    """The roadmap page renders ROADMAP.md: its list items equal the file's, in order."""
    if not ROADMAP.is_file():
        return ["ROADMAP.md missing at the repository root"]
    want = md_list_items(ROADMAP.read_text())
    if not want:
        return ["ROADMAP.md has no list items"]
    src = page_html(pub, "roadmap/index.html")
    if src is None:
        return ["roadmap/index.html missing"]
    m = re.search(r'<div class="roadmap">(.*?)</div>', src, flags=re.S)
    if not m:
        return ['roadmap page has no <div class="roadmap"> block']
    got = [ws(pre_text(li)) for li in re.findall(r"<li>(.*?)</li>", m.group(1), flags=re.S)]
    if got != want:
        return [f"roadmap list differs from ROADMAP.md:\n  page: {got}\n  file: {want}"]
    return []


def faq_questions(pub):
    """The FAQ has at least ten questions as headings."""
    src = page_html(pub, "faq/index.html")
    if src is None:
        return ["faq/index.html missing"]
    qs = [h for h in headings(src) if h.endswith("?")]
    return [] if len(qs) >= 10 else [f"faq has {len(qs)} question headings, want at least 10"]


ARCH_TOPICS = {  # topic -> regex one heading must match (case-insensitive)
    "everything is a plugin": r"everything is a plugin",
    "services and commands": r"services.*commands|commands.*services",
    "static manifests": r"static manifest",
    "priority": r"priority",
    "regions": r"region",
    "the main loop": r"main loop",
    "crash safety": r"crash",
}


def architecture_topics(pub):
    """The architecture page has a heading for each topic it must explain."""
    src = page_html(pub, "architecture/index.html")
    if src is None:
        return ["architecture/index.html missing"]
    hs = headings(src)
    return [f"architecture has no heading about {topic} (/{rx}/)"
            for topic, rx in ARCH_TOPICS.items()
            if not any(re.search(rx, h, flags=re.I) for h in hs)]


def front_matter(path):
    parts = path.read_text().split("+++")
    return parts[1] if len(parts) > 2 else ""


def content_url(path):
    """Site path of a content file: content/a/_index.md -> /a/, content/a/b.md -> /a/b/."""
    rel = path.relative_to(CONTENT).with_suffix("")
    parts = list(rel.parts)
    if parts[-1] == "_index":
        parts.pop()
    return "/" + "".join(p + "/" for p in parts)


def nav_complete(pub):
    """Every non-draft content page and section appears in the site nav."""
    src = page_html(pub, "index.html")
    if src is None:
        return ["index.html missing"]
    m = re.search(r'<nav class="site-nav"[^>]*>(.*?)</nav>', src, flags=re.S)
    if not m:
        return ["index.html has no site nav"]
    linked = {re.sub(r"^https?://[^/]+", "", h) for h in re.findall(r'href="([^"]+)"', m.group(1))}
    fails = []
    for md in sorted(CONTENT.rglob("*.md")):
        if re.search(r"^\s*draft\s*=\s*true\s*$", front_matter(md), flags=re.M):
            continue
        url = content_url(md)
        if url not in linked:
            fails.append(f"{md.relative_to(CONTENT)} ({url}) is not in the nav")
    return fails


CHECKS = [cname, icons_linked, theme_boot, no_external, fonts_local, responsive,
          no_internal_refs, tokens, copy_button, search, ids_exist, cli_exact, home,
          plugins_pages, first_plugin_build, cpp_page,
          host_api_complete, services_complete, keys_complete, events_complete,
          diagnostics_complete,
          roadmap_single_source, faq_questions, architecture_topics, nav_complete]
DRAFT_CHECKS = [components, examples_verbatim, code_tokens]


# ---------------------------------------------------------------- README / DESIGN

def readme_example(readme):
    text = readme.read_text()
    blocks = re.findall(r"^```c\n(.*?)^```", text, re.S | re.M)
    if len(blocks) != 1:
        return [f"README has {len(blocks)} c blocks, expected 1"]
    if blocks[0] != (ROOT / "examples/hello/hello.c").read_text():
        return ["README c block differs from examples/hello/hello.c"]
    return []


def readme_links(readme):
    t = readme.read_text()
    out = []
    for needle in ("https://axon.twankuipers.nl", "ROADMAP.md",
                   "cmake-single-platform.yml", "docs.yml", "903F00", "006A63",
                   "prefers-color-scheme: dark", "docs/static/img/logo-dark.svg",
                   "docs/static/img/logo.svg", "<picture>", "--plugin-dir DIR",
                   "CMake 3.23"):
        if needle not in t:
            out.append(f"README lacks {needle!r}")
    for url in re.findall(r"https://img\.shields\.io/github/actions/workflow/status/\S+?(?=[\")\s])", t):
        if re.search(r"[?&]color=", url):
            out.append(f"status badge forces color= (hides pass/fail): {url}")
    if INTERNAL_WORD in t.lower():
        out.append(f"README mentions {INTERNAL_WORD}")
    if re.search(r"always exits", t, re.I):
        out.append("README claims Ctrl-C always exits")
    return out


def design_md(_readme):
    t = DESIGN.read_text()
    return [f"DESIGN.md contains {n!r}" for n in ("components/", "@components", ".html")
            if n in t]


README_CHECKS = [readme_example, readme_links, design_md]


def main(argv):
    argv = list(argv)
    readme = None
    if "--readme" in argv:
        i = argv.index("--readme")
        readme = Path(argv[i + 1])
        del argv[i:i + 2]
    args = [a for a in argv[1:] if a != "--drafts"]
    drafts = len(args) != len(argv) - 1
    if len(args) != 1:
        print(__doc__.strip().splitlines()[2])
        return 2
    pub = Path(args[0])
    if not pub.is_dir():
        print(f"FAIL site: {pub} is not a directory")
        return 1
    checks = CHECKS + (DRAFT_CHECKS if drafts else [])
    if readme:
        checks = checks + README_CHECKS
    failed = 0
    for check in checks:
        msgs = check(readme if check in README_CHECKS else pub)
        if msgs:
            failed += 1
            for m in msgs:
                print(f"FAIL {check.__name__}: {m}")
        else:
            print(f"PASS {check.__name__}")
    print(f"{len(checks) - failed}/{len(checks)} checks passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
