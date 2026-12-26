"""Contact sheets of the game pictures (lrv_test.sh look), three moments per object side by side, with the share of pixels that changed."""
import os

import numpy as np
from PIL import Image, ImageDraw

from lrv_look_shots import SHOTS

T = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/living_river/test/"
names = [n for n in SHOTS if os.path.exists(T + n + "_a.png")]
print("missing", [n for n in SHOTS if n not in names])
for page in range(0, len(names), 4):
    rows = names[page:page + 4]
    sheet = Image.new("RGB", (3 * 520, len(rows) * 293))
    for r, n in enumerate(rows):
        p = [Image.open("%s%s_%s.png" % (T, n, f)).convert("RGB").resize((1040, 586)) for f in "abc" if os.path.exists("%s%s_%s.png" % (T, n, f))]
        a = [np.asarray(q).astype(int) for q in p]
        moved = [100 * float((np.abs(a[k + 1] - a[k]).max(2) > 28).mean()) for k in range(len(a) - 1)]
        for c, q in enumerate(p):
            sheet.paste(q.resize((520, 293)), (520 * c, 293 * r))
        ImageDraw.Draw(sheet).text((8, 6 + 293 * r), "%s  changed pixels %s %%" % (n, ", ".join("%.2f" % m for m in moved)), fill=(255, 255, 255))
        print("%-14s changed %% between frames %s" % (n, ["%.2f" % m for m in moved]))
    sheet.save(T + "sheet_%d.jpg" % (page // 4), quality=88)
