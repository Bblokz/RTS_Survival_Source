"""System python (PIL): compose render_landing.py tiles into one sheet per clip and view.
  python make_landing_sheets.py <tag>   -> Saved/CrewEscape/Anims/landing/sheets/<tag>/<clip>_<view>.png
"""
import json
import os
import sys
from PIL import Image, ImageDraw, ImageEnhance

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/landing/'
TAG = sys.argv[1] if len(sys.argv) > 1 else 'v1'
data = json.load(open(ROOT + f'tiles/{TAG}/tiles.json'))
out_dir = ROOT + f'sheets/{TAG}/'
os.makedirs(out_dir, exist_ok=True)
groups = {}
for t in data['tiles']:
    groups.setdefault((t['clip'], t['view']), []).append(t)
for (clip, view), tiles in groups.items():
    rows0 = sorted({t['row'] for t in tiles}, key=lambda r: ['scavenger', 'soviet'].index(r))
    frames0 = sorted({t['frame'] for t in tiles})
    per = int(os.environ.get('CE_PER_ROW', '8'))
    # Wrap long clips: each (mesh row, chunk of `per` frames) is one sheet row.
    rows = [(r, c) for r in rows0 for c in range((len(frames0) + per - 1) // per)]
    frames = list(range(per))
    w, h = Image.open(tiles[0]['file']).size
    head = 18
    sheet = Image.new('RGB', (len(frames) * w, len(rows) * (h + head) + 22), (30, 30, 30))
    draw = ImageDraw.Draw(sheet)
    name = clip.split('/')[-1]
    draw.text((6, 4), f'{name} {view} (side: camera tracks the body; front: fixed; root travel applied, slab top = Z 0, width {tiles[0]["ortho_width"]} cm)',
              fill=(255, 255, 0))
    for t in tiles:
        x, y = (t['frame'] % per) * w, 22 + rows.index((t['row'], t['frame'] // per)) * (h + head)
        img = ImageEnhance.Brightness(Image.open(t['file']).convert('RGB')).enhance(2.2)
        sheet.paste(img, (x, y + head))
        draw.text((x + 4, y + 3), f'{t["row"][:4]} t={t["time"]:.2f}', fill=(255, 255, 255))
        if x:
            draw.line([(x, y + head), (x, y + head + h)], fill=(90, 90, 90))
    path = out_dir + f'{name}_{view}.png'
    sheet.save(path)
    print(path)
