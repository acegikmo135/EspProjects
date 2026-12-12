#!/usr/bin/env python3
"""Convert simulator PPM screenshots into labelled contact sheets (PNG).  usage: sim_view.py <shotsdir> <out.png> name1 name2 ..."""
import sys
from PIL import Image, ImageDraw
d, out, names = sys.argv[1], sys.argv[2], sys.argv[3:]
S = 2
W, H = 240 * S, 320 * S
cols = min(len(names), 3)
rows = (len(names) + cols - 1) // cols
sheet = Image.new("RGB", (cols * (W + 8) + 8, rows * (H + 28) + 8), (60, 60, 64))
dr = ImageDraw.Draw(sheet)
for i, n in enumerate(names):
    try:
        im = Image.open(f"{d}/{n}.ppm").convert("RGB").resize((W, H), Image.LANCZOS)
    except Exception as e:
        im = Image.new("RGB", (W, H), (120, 0, 0))
    x, y = 8 + (i % cols) * (W + 8), 8 + (i // cols) * (H + 28)
    dr.text((x, y), n, fill=(255, 255, 255)); sheet.paste(im, (x, y + 16))
sheet.save(out)
