#!/bin/bash
# make-vtx-icons.sh — regenerate the VTX app icon and input-source icons.
#
# Draws everything with Scripts/make_vtx_icons.swift, builds the asset catalog and
# AppIcon.icns with Scripts/make_appicon.py, then swaps the 16/32 px slices for the
# X-only small logo (the full "VTX" wordmark is unreadable at that size).
set -euo pipefail
cd "$(dirname "$0")/.."
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

swift Scripts/make_vtx_icons.swift "$work"
python3 Scripts/make_appicon.py "$work/logo-1024.png" App/Resources/Assets.xcassets

python3 - "$work/logo-small.png" <<'PY'
import os, struct, sys
from PIL import Image
small = Image.open(sys.argv[1]).convert('RGBA')
d = 'App/Resources/Assets.xcassets/AppIcon.appiconset'
for px in (16, 32):
    q = small.resize((px, px), Image.LANCZOS).quantize(
        colors=256, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.FLOYDSTEINBERG)
    q.save(os.path.join(d, f'icon_{px}.png'), optimize=True)
types = [('ic04', 16), ('ic11', 32), ('ic05', 32), ('ic12', 64), ('ic07', 128),
         ('ic13', 256), ('ic08', 256), ('ic14', 512), ('ic09', 512), ('ic10', 1024)]
body = b''
for t, px in types:
    data = open(os.path.join(d, f'icon_{px}.png'), 'rb').read()
    body += t.encode() + struct.pack('>I', len(data) + 8) + data
with open('App/Resources/AppIcon.icns', 'wb') as f:
    f.write(b'icns' + struct.pack('>I', len(body) + 8) + body)
PY

# Menu bar: letters in an outlined box. Input-source list and palette: filled box.
# MenuIcon1.pdf is MenuIconSwitcher's default source; it copies it over MenuIcon.pdf
# at launch, so the two must match.
cp "$work/VI-outline.pdf" App/Resources/MenuIcon.pdf
cp "$work/VI-outline.pdf" App/Resources/MenuIcon1.pdf
cp "$work/VI-filled.pdf"  App/Resources/MenuIconList.pdf
cp "$work/CM-outline.pdf" App/Resources/MenuIconAlt.pdf
cp "$work/CM-filled.pdf"  App/Resources/MenuIconAltList.pdf
echo "icons regenerated"
