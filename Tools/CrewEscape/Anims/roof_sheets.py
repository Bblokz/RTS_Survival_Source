"""System python (PIL): roof_render.py tiles -> one sheet per clip and view, rows = crew meshes, columns = frames.
  python roof_sheets.py <tag>   -> Saved/CrewEscape/Anims/roof_sheets/<tag>/<kind>_<view>.png
"""
import json
import os
import sys
from PIL import Image, ImageDraw, ImageEnhance

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/'
TAG = sys.argv[1] if len(sys.argv) > 1 else 'r1'
data = json.load(open(ROOT + f'roof_tiles/{TAG}/tiles.json'))
out_dir = ROOT + f'roof_sheets/{TAG}/'
os.makedirs(out_dir, exist_ok=True)
groups = {}
for t in data['tiles']:
    groups.setdefault((t['kind'], t['view']), []).append(t)
for (kind, view), tiles in groups.items():
    rows = sorted({t['row'] for t in tiles}, key=lambda r: ['scavenger', 'soviet'].index(r))
    frames = sorted({t['frame'] for t in tiles})
    w, h = Image.open(tiles[0]['file']).size
    head = 18
    sheet = Image.new('RGB', (len(frames) * w, len(rows) * (h + head) + 22), (30, 30, 30))
    draw = ImageDraw.Draw(sheet)
    draw.text((6, 4), f'AN_CrewEscape_Emerge_{kind} {view} (root motion applied; grey = roof/wall, origin = socket; '
                      f'width {tiles[0]["ortho_width"]} cm)', fill=(255, 255, 0))
    for t in tiles:
        r, c = rows.index(t['row']), frames.index(t['frame'])
        img = ImageEnhance.Brightness(Image.open(t['file']).convert('RGB')).enhance(2.2)
        x, y = c * w, 22 + r * (h + head)
        sheet.paste(img, (x, y + head))
        draw.text((x + 4, y + 3), f'{t["row"]} t={t["time"]:.2f}', fill=(255, 255, 255))
    path = out_dir + f'{kind}_{view}.png'
    sheet.save(path)
    print(path)
