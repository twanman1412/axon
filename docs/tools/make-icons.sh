#!/usr/bin/env bash
# Regenerates every raster asset from the SVGs. Needs rsvg-convert and python3.
# social.png needs IBM Plex Sans visible to fontconfig, e.g. FONTCONFIG_FILE
# pointing at a config whose <dir> holds Plex Sans TTFs (fontTools can convert
# the woff2 files in static/fonts). Without it the card falls back to DejaVu.
# Dark logo colour decision: amber #AE4D09 (3.41:1) and teal #0D7264 (3.19:1)
# already meet 3:1 on #1B110C, so only ink changes (#241F19 -> #F2DFD6, 14.4:1).
set -euo pipefail
cd "$(dirname "$0")/../static"

PAPER='#FFF8F6'
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT

# Padded icon: logo at 70% of the canvas, centred on paper.
icon() { # size out
  local s=$1 out=$2 in=$(( $1 * 70 / 100 )) off=$(( $1 * 15 / 100 ))
  rsvg-convert -w "$in" -h "$in" img/logo.svg -o "$tmp/l.png"
  cat > "$tmp/w.svg" <<EOF
<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="$s" height="$s">
<rect width="$s" height="$s" fill="$PAPER"/>
<image x="$off" y="$off" width="$in" height="$in" xlink:href="$tmp/l.png"/></svg>
EOF
  rsvg-convert "$tmp/w.svg" -o "$out"
}
icon 180 apple-touch-icon.png
icon 192 icon-192.png
icon 512 icon-512.png

# Social card 1200x630: logo, wordmark, tagline on paper.
rsvg-convert -w 300 -h 300 img/logo.svg -o "$tmp/logo300.png"
cat > "$tmp/social.svg" <<EOF
<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="1200" height="630">
<rect width="1200" height="630" fill="$PAPER"/>
<image x="110" y="165" width="300" height="300" xlink:href="$tmp/logo300.png"/>
<text x="470" y="320" font-family="IBM Plex Sans, DejaVu Sans, sans-serif" font-weight="700" font-size="140" fill="#241F19">axon</text>
<text x="474" y="395" font-family="IBM Plex Sans, DejaVu Sans, sans-serif" font-size="34" fill="#53433A">A terminal editor kernel where</text>
<text x="474" y="440" font-family="IBM Plex Sans, DejaVu Sans, sans-serif" font-size="34" fill="#53433A">everything is a plugin.</text>
<rect x="474" y="475" width="120" height="6" fill="#903F00"/>
</svg>
EOF
rsvg-convert "$tmp/social.svg" -o img/social.png

# favicon.ico: 16/32/48 PNG-in-ICO (transparent background).
for n in 16 32 48; do rsvg-convert -w $n -h $n favicon.svg -o "$tmp/i$n.png"; done
python3 - "$tmp" <<'PY'
import struct, sys
d = sys.argv[1]
sizes = (16, 32, 48)
imgs = [open(f"{d}/i{n}.png", "rb").read() for n in sizes]
out = struct.pack("<HHH", 0, 1, len(sizes))
off = 6 + 16 * len(sizes)
for n, b in zip(sizes, imgs):
    out += struct.pack("<BBBBHHII", n, n, 0, 0, 1, 32, len(b), off)
    off += len(b)
open("favicon.ico", "wb").write(out + b"".join(imgs))
PY
