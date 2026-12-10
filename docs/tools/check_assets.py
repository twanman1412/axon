#!/usr/bin/env python3
"""Check the docs logo and icon assets. Exit 0 if all pass, else one line per failure."""
import json, re, shutil, struct, subprocess, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
STATIC = ROOT / "docs" / "static"
FILLS = {"#AE4D09", "#241F19", "#0D7264"}
DARK_BG = "#1B110C"
fails = []


def fail(check, msg):
    fails.append(f"{check}: {msg}")


def read(p):
    try:
        return Path(p).read_text()
    except OSError:
        fail("io", f"missing {Path(p).relative_to(ROOT)}")
        return None


def lum(h):
    c = [int(h[i:i + 2], 16) / 255 for i in (1, 3, 5)]
    c = [x / 12.92 if x <= 0.03928 else ((x + 0.055) / 1.055) ** 2.4 for x in c]
    return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]


def contrast(a, b):
    la, lb = sorted((lum(a), lum(b)), reverse=True)
    return (la + 0.05) / (lb + 0.05)


def fills_of(s):
    return re.findall(r'<path[^>]*\bfill="(#[0-9A-Fa-f]{6})"', s)


def bounds(path):
    """Content bounds via inkscape (union of all path bboxes); None if none found."""
    out = subprocess.run(["inkscape", "--query-all", str(path)], capture_output=True, text=True).stdout
    xs0, ys0, xs1, ys1 = [], [], [], []
    for line in out.splitlines():
        n, x, y, w, h = line.split(",")
        if n.startswith("path"):
            x, y, w, h = map(float, (x, y, w, h))
            xs0.append(x); ys0.append(y); xs1.append(x + w); ys1.append(y + h)
    if not xs0:
        return None
    return min(xs0), min(ys0), max(xs1), max(ys1)


def logo_clean(p):
    s = read(p)
    if s is None:
        return
    n = "logo_clean " + str(Path(p).relative_to(ROOT))
    if "<metadata" in s: fail(n, "has <metadata")
    if "c2pa" in s.lower(): fail(n, "mentions c2pa")
    if "<rect" in s: fail(n, "has <rect")
    m = re.search(r'viewBox="([\d.\s-]+)"', s)
    if not m:
        fail(n, "no viewBox"); return
    x, y, w, h = map(float, m.group(1).split())
    if w != h: fail(n, "viewBox not square")
    if HAVE_INKSCAPE:
        b = bounds(p)
        if b is None:
            fail(n, "inkscape returned no path bounds")
        else:
            bx0, by0, bx1, by1 = b
            # inkscape reports coordinates relative to the viewBox origin
            pads = [bx0, by0, w - bx1, h - by1]
            if max(pads) - min(pads) > 2: fail(n, f"uneven padding {pads}")
    if set(fills_of(s)) != FILLS or len(fills_of(s)) != 3:
        fail(n, f"fills {fills_of(s)} != the three source fills")


def logo_dark():
    p = STATIC / "img" / "logo-dark.svg"
    s = read(p)
    if s is None:
        return
    light = read(STATIC / "img" / "logo.svg")
    f = fills_of(s)
    if len(f) != 3: fail("logo_dark", "expected 3 paths")
    if "#F2DFD6" not in f: fail("logo_dark", "ink not #F2DFD6")
    if "#241F19" in f: fail("logo_dark", "old ink still present")
    for c in f:
        r = contrast(c, DARK_BG)
        if r < 3: fail("logo_dark", f"{c} contrast {r:.2f} < 3 on {DARK_BG}")
    if light:
        d = lambda t: re.findall(r'\bd="([^"]+)"', t)
        if d(s) != d(light): fail("logo_dark", "path data differs from light logo")


def favicon_svg():
    s = read(STATIC / "favicon.svg")
    if s is not None and "@media (prefers-color-scheme: dark)" not in s:
        fail("favicon_svg", "no dark media query")


def png_size(p):
    try:
        b = Path(p).read_bytes()
    except OSError:
        fail("rasters", f"missing {Path(p).relative_to(ROOT)}"); return None
    if b[:8] != b"\x89PNG\r\n\x1a\n": fail("rasters", f"{Path(p).name} not PNG"); return None
    return struct.unpack(">II", b[16:24])


def rasters():
    for name, want in [("apple-touch-icon.png", (180, 180)), ("icon-192.png", (192, 192)),
                       ("icon-512.png", (512, 512)), ("img/social.png", (1200, 630))]:
        got = png_size(STATIC / name)
        if got and got != want: fail("rasters", f"{name} is {got}, want {want}")
    try:
        b = (STATIC / "favicon.ico").read_bytes()
    except OSError:
        fail("rasters", "missing favicon.ico"); return
    if b[:4] != b"\x00\x00\x01\x00": fail("rasters", "favicon.ico bad header"); return
    n = struct.unpack("<H", b[4:6])[0]
    sizes = sorted((b[6 + 16 * i] or 256) for i in range(n))
    if sizes != [16, 32, 48]: fail("rasters", f"favicon.ico sizes {sizes}, want [16, 32, 48]")


def manifest():
    s = read(STATIC / "site.webmanifest")
    if s is None:
        return
    try:
        m = json.loads(s)
    except ValueError as e:
        fail("manifest", f"invalid JSON: {e}"); return
    if m.get("name") != "axon": fail("manifest", "name != axon")
    if m.get("theme_color") != "#903F00": fail("manifest", "theme_color")
    if m.get("background_color") != "#FFF8F6": fail("manifest", "background_color")
    sz = {i.get("sizes") for i in m.get("icons", [])}
    if not {"192x192", "512x512"} <= sz: fail("manifest", f"icons {sz}")


HAVE_INKSCAPE = shutil.which("inkscape") is not None
if not HAVE_INKSCAPE:
    print("SKIP logo padding (inkscape not found)")
logo_clean(ROOT / "logo.svg")
logo_clean(STATIC / "img" / "logo.svg")
logo_dark()
favicon_svg()
rasters()
manifest()
for f in fails:
    print("FAIL " + f)
sys.exit(1 if fails else 0)
