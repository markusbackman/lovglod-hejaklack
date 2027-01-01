#!/usr/bin/env bash
# Builds tools/host_render.cpp with the desktop compiler and renders every
# scene to build/host/, plus a contact sheet (needs Pillow, see make_fonts.py).
#
#   tools/host_render.sh              1.46" (412 px), theme klassisk
#   tools/host_render.sh lcd128 guld  1.28" (240 px), theme guld
set -euo pipefail
cd "$(dirname "$0")/.."

BOARD=${1:-lcd146}
THEME=${2:-klassisk}
DEF=$([ "$BOARD" = lcd128 ] && echo BOARD_LCD128 || echo BOARD_LCD146)
OUT=build/host/$BOARD-$THEME
mkdir -p "$OUT"

c++ -std=c++17 -O2 -D$DEF -Iinclude -Isrc \
    tools/host_render.cpp src/face.cpp src/face_life.cpp src/raster.cpp -o build/host/render-$BOARD
build/host/render-$BOARD "$OUT" "$THEME"

PY=${PYTHON:-../.venv/bin/python}
"$PY" - "$OUT" <<'EOF'
import sys, glob, os
from PIL import Image, ImageDraw
out = sys.argv[1]
files = sorted(glob.glob(os.path.join(out, "*.ppm")), key=os.path.getmtime)
ims = [Image.open(f) for f in files]
w, h = ims[0].size
cols = 8
rows = (len(ims) + cols - 1) // cols
sheet = Image.new("RGB", (cols * (w + 10) + 10, rows * (h + 30) + 10), (7, 25, 18))
d = ImageDraw.Draw(sheet)
for i, (im, f) in enumerate(zip(ims, files)):
    x, y = 10 + (i % cols) * (w + 10), 10 + (i // cols) * (h + 30)
    mask = Image.new("L", (w, h), 0)
    ImageDraw.Draw(mask).ellipse((0, 0, w - 1, h - 1), fill=255)
    sheet.paste(im, (x, y), mask)
    d.text((x, y + h + 4), os.path.basename(f)[:-4], fill=(255, 208, 0))
sheet.save(os.path.join(out, "sheet.png"))
print("sheet:", os.path.join(out, "sheet.png"))
EOF
