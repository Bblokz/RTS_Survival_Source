"""System python (PIL): composes render_side_door.py tiles into one sheet per clip and row.
  python sd_mesh_sheets.py <tag>   -> Saved/CrewEscape/Anims/side_door/sheets/mesh_<tag>_<clip>_<row>.png
Top strip: SIDE view (Y = out of the vehicle to the right, grey block = vehicle below the sill, slab = ground);
bottom strip: FRONT view. Root motion is applied (actor moved by the root offset)."""
import json
import os
import sys
from PIL import Image, ImageDraw
ROOT = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/side_door/'
tag = sys.argv[1]
data = json.load(open(ROOT + 'tiles/' + tag + '/tiles.json'))
print('\n'.join(data['log']))
groups = {}
for t in data['tiles']:
    groups.setdefault((t['clip'], t['row']), []).append(t)
os.makedirs(ROOT + 'sheets', exist_ok=True)
for (clip, row), tiles in groups.items():
    frames = sorted({t['frame'] for t in tiles})
    size = Image.open(tiles[0]['file']).size[0]
    sheet = Image.new('RGB', (len(frames) * size, 2 * size + 34), (30, 30, 34))
    d = ImageDraw.Draw(sheet)
    d.text((4, 2), f'{clip}  {row}  top: SIDE (out = right)  bottom: FRONT', fill=(255, 255, 0))
    for t in tiles:
        x = frames.index(t['frame']) * size
        y = 18 + (0 if t['view'] == 'side' else size + 16)
        im = Image.open(t['file']).convert('RGB')
        sheet.paste(im, (x, y))
        d.text((x + 3, y + 2), f't={t["time"]:.2f} w={t["ortho_width"]:.0f}', fill=(255, 255, 255))
    out = ROOT + f'sheets/mesh_{tag}_{clip.replace("AN_CrewEscape_Emerge_", "")}_{row}.png'
    sheet.save(out)
    print(out)
