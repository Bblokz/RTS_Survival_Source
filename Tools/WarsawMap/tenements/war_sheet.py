"""Contact sheet of the collapse pictures (set "look"): python war_sheet.py  -> Saved/Warsaw/tenements/test/look/sheet_<n>.jpg"""
import glob
import os
import re

from PIL import Image, ImageDraw

D = 'D:/UE5Projects/RTS_Survival/Saved/Warsaw/tenements/test/look/'
TIMES = ('0_5s', '1_0s', '1_6s', '2_4s', '3_4s', '5_0s')
keys = sorted({re.match(r'death_(.+)_0_5s', os.path.basename(p)).group(1) for p in glob.glob(D + 'death_*_0_5s.png')}, key=lambda k: os.path.getmtime(D + 'death_%s_0_5s.png' % k))
for n in range(0, len(keys), 3):
    part = keys[n:n + 3]
    sheet = Image.new('RGB', (6 * 400, len(part) * 260))
    draw = ImageDraw.Draw(sheet)
    for r, k in enumerate(part):
        for c, t in enumerate(TIMES):
            path = D + 'death_%s_%s.png' % (k, t)
            if os.path.exists(path):
                im = Image.open(path).convert('RGB')
                w, h = im.size
                sheet.paste(im.crop((int(w * .14), int(h * .12), int(w * .86), int(h * .95))).resize((396, 256)), (c * 400, r * 260))
                draw.text((c * 400 + 6, r * 260 + 4), k + ' ' + t, fill=(255, 255, 0))
    sheet.save(D + 'sheet_%d.jpg' % (n // 3), quality=88)
    print(D + 'sheet_%d.jpg' % (n // 3), part)
