"""System python (PIL): compose render_tiles.py output into contact sheets, one per clip and view.
  python make_sheets.py <tag>
Rows: Manny source, Scavenger (SK_PostApoSoldier) RT_, Soviet (SK_RussianSoldier) RT_. Columns: evenly spaced frames.
Writes Saved/CrewEscape/Anims/sheets/<tag>/<clip>_<view>.png. Alpha is dropped (scene capture exports alpha 0).
"""
import json
import os
import sys
from PIL import Image, ImageDraw, ImageEnhance

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/'
TAG = sys.argv[1] if len(sys.argv) > 1 else 'v1'
data = json.load(open(ROOT + f'tiles/{TAG}/tiles.json'))
out_dir = ROOT + f'sheets/{TAG}/'
os.makedirs(out_dir, exist_ok=True)
ROWS = ['manny', 'scavenger', 'soviet']
LABEL = {'manny': 'SRC Manny', 'scavenger': 'RT Scavenger', 'soviet': 'RT Soviet'}
groups = {}
for t in data['tiles']:
    groups.setdefault((t['clip'], t['view']), []).append(t)
written = []
for (clip, view), tiles in groups.items():
    frames = sorted({t['frame'] for t in tiles})
    first = Image.open(tiles[0]['file'])
    w, h = first.size
    head = 22
    sheet = Image.new('RGB', (len(frames) * w, len(ROWS) * (h + head) + 24), (30, 30, 30))
    draw = ImageDraw.Draw(sheet)
    name = clip.split('/')[-1]
    draw.text((6, 4), f'{name}  {view} view (ortho, level camera, grid slab top = ground Z 0, width {tiles[0]["ortho_width"]} cm)', fill=(255, 255, 0))
    for t in tiles:
        r = ROWS.index(t['row'])  # a control clip has no Manny row: that strip stays empty
        c = frames.index(t['frame'])
        img = Image.open(t['file']).convert('RGB')
        if t['row'] != 'manny':
            img = ImageEnhance.Brightness(img).enhance(2.2)  # crew base colours are dark
        x, y = c * w, 24 + r * (h + head)
        sheet.paste(img, (x, y + head))
        draw.text((x + 4, y + 4), f'{LABEL[t["row"]]} t={t["time"]:.2f}s', fill=(255, 255, 255))
    path = out_dir + f'{name}_{view}.png'
    sheet.save(path)
    written.append(path)
print('\n'.join(written))
