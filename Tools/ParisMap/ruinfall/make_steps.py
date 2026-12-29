"""One picture with the steps of a fall, from the frames of run_show.sh.
usage: python make_steps.py <tag> <out.jpg> [title]      frames in Saved/Paris/ruins2/fall/show/<tag>/, 15 a second"""
import os, re, sys
from PIL import Image, ImageDraw, ImageFont
ROOT = 'D:/UE5Projects/RTS_Survival/Saved/Paris/ruins2/fall/show/'
tag, out = sys.argv[1], sys.argv[2]
title = sys.argv[3] if len(sys.argv) > 3 else tag
folder = ROOT + tag + '/'
hits = [(int(a), int(b), int(c)) for a, b, c in re.findall(r'SHOW hit (\d+) at picture (\d+) falls=(\d+)', open(folder + 'game.log', encoding='utf8', errors='ignore').read())]
broke = next((h for h in hits if h[2] > 0), hits[-1])
frames = sorted(int(f[2:6]) for f in os.listdir(folder) if re.match(r'f_\d+\.png', f))
steps = [('before', -1000), ('last hit, crack', 0.07), ('0.3 s', .3), ('0.8 s', .8), ('1.5 s', 1.5), ('2 s', 2.), ('3 s', 3.), ('settled', 1000)]
W, H = 800, 450
sheet = Image.new('RGB', (W * 2 + 10, (H + 5) * 4 + 50), (18, 18, 18))
draw = ImageDraw.Draw(sheet)
font = ImageFont.truetype('C:/Windows/Fonts/segoeui.ttf', 24)
draw.text((12, 8), '%s: %d shells of 221 damage' % (title, broke[0]), fill='white', font=font)
for i, (name, t) in enumerate(steps):
    want = broke[1] + round(t * 15)
    pick = min(frames, key=lambda f: abs(f - want))
    img = Image.open(folder + 'f_%04d.png' % pick).convert('RGB').resize((W, H), Image.LANCZOS)
    x, y = (i % 2) * (W + 10), 50 + (i // 2) * (H + 5)
    sheet.paste(img, (x, y))
    draw.rectangle((x, y, x + 210, y + 34), fill=(0, 0, 0)); draw.text((x + 8, y), name, fill='white', font=font)
sheet.save(out, quality=88)
print(out, sheet.size, 'hits', broke[0], 'pictures', len(frames))
