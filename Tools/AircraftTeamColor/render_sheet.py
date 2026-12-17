"""render_sheet.py <out.jpg> <label=png_dir or 'stock'>... : one row per aircraft, columns = texture sets x views."""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

import aircraft as ac

tw = ac.tw
VIEWS = [(70, -62), (200, -40), (90, -89.5)]
S = 360


def row(name, sets):
    r = tw.Renderer(name)
    cells = []
    for label, folder in sets:
        if folder == "stock":
            t = ac.tex(ac.FRAMES[name][1])
        else:
            t = tw.load_texture(os.path.join(folder, name + ".png"))
        for y, p in VIEWS:
            cells.append(r.render(t, yaw_deg=y, pitch_deg=p, size=S))
        small = cells[-3].resize((60, 60), Image.LANCZOS).resize((S // 2, S // 2), Image.NEAREST)
        cells.append(small)
    return cells


if __name__ == "__main__":
    out = sys.argv[1]
    sets = [a.split("=", 1) for a in sys.argv[2:] if "=" in a]
    names = [a for a in sys.argv[2:] if "=" not in a] or list(ac.FRAMES)
    W = len(sets) * (3 * S + S // 2)
    sheet = Image.new("RGB", (W + 70, len(names) * S + 22), (50, 50, 50))
    d = ImageDraw.Draw(sheet)
    for j, (label, _) in enumerate(sets):
        d.text((70 + j * (3 * S + S // 2) + 6, 5), label + "  (RTS camera | rear-low | top | RTS size)", fill=(255, 255, 255))
    for i, n in enumerate(names):
        x = 70
        for k, c in enumerate(row(n, sets)):
            sheet.paste(c, (x, 22 + i * S + (S // 4 if c.width < S else 0)))
            x += c.width
        d.text((6, 22 + i * S + S // 2), n, fill=(255, 255, 255))
    sheet.save(out, quality=86)
    print(out)
