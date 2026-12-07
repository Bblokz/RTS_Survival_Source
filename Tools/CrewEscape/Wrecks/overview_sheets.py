"""Overview contact sheets of every crew-leavable wreck mesh (top + side, no sockets), for planning review.
python overview_sheets.py -> Saved/CrewEscape/Wrecks/overview/sheet_XX.png + per-mesh raw previews."""
import json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geomlib as g
from PIL import Image, ImageDraw

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Wrecks/'
OUT = ROOT + 'overview/'
os.makedirs(OUT, exist_ok=True)
inv = json.load(open(ROOT + 'inventory.json'))
raw = json.load(open(ROOT + 'raw_inventory.json'))
meshes = [m for m in inv['unique_meshes'] if m['crew_leavable']]
meshes.sort(key=lambda m: m['static_mesh'])
cells = []
for m in meshes:
    name = m['name']
    prefix = OUT + name
    if not (os.path.exists(prefix + '_top.png') and os.path.exists(prefix + '_side.png')):
        v, t = g.load_geo(name)
        sockets = raw['meshes'][m['static_mesh']].get('sockets', [])
        g.render_views(v, t, [], name, prefix, extra_marks=[{'name': s['name'], 'loc': s['loc']} for s in sockets
                                                             if s['name'] in ('T_0', 'EngineFire', 'Turret')])
    top = Image.open(prefix + '_top.png'); side = Image.open(prefix + '_side.png')
    w = 520
    top.thumbnail((w, 330)); side.thumbnail((w, 200))
    cell = Image.new('RGB', (w, 330 + 200 + 4), (10, 10, 12))
    cell.paste(top, (0, 0)); cell.paste(side, (0, 334))
    d = ImageDraw.Draw(cell)
    d.rectangle([0, 0, w - 1, 533], outline=(90, 90, 90))
    d.text((4, 518), '%s | %s | %s' % (name[:40], ','.join(m['roles']), ','.join(m['size_classes'])), fill=(255, 255, 0))
    cells.append(cell)
    print(name, flush=True)
per = 9
for s in range(0, len(cells), per):
    group = cells[s:s + per]
    sheet = Image.new('RGB', (520 * 3, 534 * ((len(group) + 2) // 3)), (0, 0, 0))
    for i, c in enumerate(group):
        sheet.paste(c, ((i % 3) * 520, (i // 3) * 534))
    sheet.save(OUT + 'sheet_%02d.png' % (s // per))
print('sheets', (len(cells) + per - 1) // per)
