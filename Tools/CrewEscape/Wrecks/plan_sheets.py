"""Contact sheets of the planned sockets (previews/<name>_top.png + _side.png), 9 meshes per sheet, for review.
python plan_sheets.py -> Saved/CrewEscape/Wrecks/plan_sheets/sheet_XX.png + index.txt (mesh -> sheet).
python plan_sheets.py <prefix> Mesh1 Mesh2 ... -> plan_sheets/<prefix>_XX.png (targeted re-review)."""
import json
import os
import sys

from PIL import Image, ImageDraw

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Wrecks/'
OUT = ROOT + 'plan_sheets/'
os.makedirs(OUT, exist_ok=True)
index = json.load(open(ROOT + 'plans/_index.json'))
names = sorted(n for n, v in index.items() if 'error' not in v)
PREFIX = 'sheet'
if len(sys.argv) > 2:
    PREFIX, names = sys.argv[1], sorted(sys.argv[2:])
W, TOP_H, SIDE_H = 520, 330, 200
cells, lines = [], []
for name in names:
    prefix = ROOT + 'previews/' + name
    if not os.path.exists(prefix + '_top.png'):
        continue
    top = Image.open(prefix + '_top.png')
    side = Image.open(prefix + '_side.png')
    top.thumbnail((W, TOP_H))
    side.thumbnail((W, SIDE_H))
    cell = Image.new('RGB', (W, TOP_H + SIDE_H + 4), (10, 10, 12))
    cell.paste(top, (0, 0))
    cell.paste(side, (0, TOP_H + 4))
    d = ImageDraw.Draw(cell)
    d.rectangle([0, 0, W - 1, TOP_H + SIDE_H + 3], outline=(90, 90, 90))
    v = index[name]
    d.text((4, TOP_H + SIDE_H - 12), '%s | %s | %s' % (name[:44], v.get('family'), 'WARN' if v.get('problems') else ''),
           fill=(255, 255, 0))
    cells.append(cell)
    lines.append('%s\t%s_%02d' % (name, PREFIX, (len(cells) - 1) // 9))
for s in range(0, len(cells), 9):
    group = cells[s:s + 9]
    sheet = Image.new('RGB', (W * 3, (TOP_H + SIDE_H + 4) * ((len(group) + 2) // 3)), (0, 0, 0))
    for i, c in enumerate(group):
        sheet.paste(c, ((i % 3) * W, (i // 3) * (TOP_H + SIDE_H + 4)))
    sheet.save(OUT + '%s_%02d.png' % (PREFIX, s // 9))
if PREFIX == 'sheet':
    open(OUT + 'index.txt', 'w').write('\n'.join(lines) + '\n')
print('sheets', (len(cells) + 8) // 9, 'meshes', len(cells))
