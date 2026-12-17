"""compare_sheet.py <out.jpg> label=dir... : one row per aircraft, RTS camera + RTS-size thumbnail per variant."""
import os
import sys

from PIL import Image, ImageDraw

import aircraft as ac

tw = ac.tw
S = 330
sets = [a.split("=", 1) for a in sys.argv[2:]]
names = list(ac.FRAMES)
cw = S + S // 3
sheet = Image.new("RGB", (60 + len(sets) * cw, 24 + len(names) * S), (48, 48, 48))
d = ImageDraw.Draw(sheet)
for j, (label, _) in enumerate(sets):
    d.text((60 + j * cw + 6, 6), label, fill=(255, 255, 255))
for i, n in enumerate(names):
    r = tw.Renderer(n)
    for j, (label, folder) in enumerate(sets):
        t = ac.tex(ac.FRAMES[n][1]) if folder == "stock" else tw.load_texture(os.path.join(folder, n + ".png"))
        im = r.render(t, yaw_deg=70, pitch_deg=-62, size=S)
        sheet.paste(im, (60 + j * cw, 24 + i * S))
        small = im.resize((48, 48), Image.LANCZOS).resize((S // 3, S // 3), Image.NEAREST)
        sheet.paste(small, (60 + j * cw + S, 24 + i * S + S // 3))
    d.text((6, 24 + i * S + S // 2), n, fill=(255, 255, 255))
sheet.save(sys.argv[1], quality=88)
print(sys.argv[1])
