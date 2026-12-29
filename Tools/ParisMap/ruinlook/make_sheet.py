"""Before | after, rows of views: python make_sheet.py <tag | tag of before,tag of after> <out.jpg> view[:x,y,w,h] ...   (crop in 1920x1080 pixels, both sides the same)"""
import sys
from PIL import Image, ImageDraw, ImageFont
W = 'D:/UE5Projects/RTS_Survival/Saved/Paris/ruins2/look/'
tag, out, views = (sys.argv[1].split(',') * 2)[:2], sys.argv[2], sys.argv[3:]
f = ImageFont.truetype('arial.ttf', 22)
s = Image.new('RGB', (1920, 540 * len(views)))
d = ImageDraw.Draw(s)
for i, v in enumerate(views):
    n, _, c = v.partition(':')
    for j, side in enumerate(('before', 'after')):
        m = Image.open(W + 'pics/%s/%s_%s.png' % (tag[j], side, n)).convert('RGB')
        if c:
            x, y, w, h = map(int, c.split(','))
            m = m.crop((x, y, x + w, y + h))
        s.paste(m.resize((960, 540), Image.LANCZOS), (960 * j, 540 * i))
        d.text((960 * j + 12, 540 * i + 8), '%s  %s' % (side, n), fill='white', font=f, stroke_width=2, stroke_fill='black')
s.save(W + out if ':' not in out else out, quality=90)
