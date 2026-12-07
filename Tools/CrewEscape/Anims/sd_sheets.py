"""System python (PIL): stick-figure sheets from sd_common.dump() json files, in a FIXED world frame (root motion
shown, unlike the mesh sheets). Side view: +Y (out of the vehicle) to the right, Z up. Front view: X to the right.
A grey block marks the vehicle (Y < 0, from the ground up to the sill = clip origin) when --hull is given.
  python sd_sheets.py <dump.json> <out.png> [--every N] [--hull SILL_Z] [--ground Z] [--cols C]
Left limbs blue, right limbs red, spine/head white; the root is a yellow dot.
"""
import json
import sys
from PIL import Image, ImageDraw

args = sys.argv[1:]
src, out = args[0], args[1]
opts = {'--zscale': '1', '--auto': None, '--every': '3', '--hull': None, '--ground': None, '--cols': '10', '--tile': '260', '--title': '', '--follow': None}
i = 2
while i < len(args):
    opts[args[i]] = args[i + 1]
    i += 2
data = json.load(open(src))
frames = data['frames']
# C++ DownScale preview: negative root Z is scaled, bones keep their offsets from the root.
zs_ = float(opts['--zscale'])
if zs_ != 1.0:
    for f in frames:
        rz = f['root'][2]
        dz = (zs_ - 1.0) * rz if rz < 0 else 0.0
        for b in f:
            f[b] = [f[b][0], f[b][1], f[b][2] + dz]
if opts['--auto'] is not None:
    opts['--hull'] = '0'
    opts['--ground'] = str(frames[-1]['root'][2])
par = data['parents']
every = int(opts['--every'])
picks = list(range(0, len(frames), every))
if picks[-1] != len(frames) - 1:
    picks.append(len(frames) - 1)
cols = int(opts['--cols'])
tile = int(opts['--tile'])
rows = (len(picks) + cols - 1) // cols
# world bounds over all frames (side: y,z ; front: x,z)
ys = [p[1] for f in frames for p in f.values()]
xs = [p[0] for f in frames for p in f.values()]
zs = [p[2] for f in frames for p in f.values()]
ground = float(opts['--ground']) if opts['--ground'] is not None else min(zs)
zmin, zmax = min(min(zs), ground) - 20, max(zs) + 20
ymin, ymax = min(min(ys), -60) - 20, max(ys) + 20
span = max(ymax - ymin, zmax - zmin)
if opts['--follow'] is not None:
    # Fixed scale, each cell centred on the pelvis (Y); a 50 cm grid shows the travel.
    span = max(float(opts['--follow']), zmax - zmin)
xmid = (min(xs) + max(xs)) / 2
scale = tile / span
head = 16
sheet = Image.new('RGB', (cols * tile * 2, rows * (tile + head) + 20), (24, 24, 28))
d = ImageDraw.Draw(sheet)
d.text((4, 3), f'{opts["--title"]}  {src.split("/")[-1]}  frames {len(frames)} ({len(frames) / data["fps"]:.2f}s)  '
               f'zscale {zs_}; every {every}; each cell: SIDE (Y right) | FRONT (X right); ground {ground:.0f}', fill=(255, 255, 0))
LEFT = ('_l',)


def colour(b):
    if b.endswith('_l'):
        return (90, 160, 255)
    if b.endswith('_r'):
        return (255, 90, 90)
    return (235, 235, 235)


for n, fi in enumerate(picks):
    f = frames[fi]
    cx, cy = (n % cols) * tile * 2, 20 + (n // cols) * (tile + head)
    for view in (0, 1):
        ox = cx + view * tile

        y_left = (f['pelvis'][1] - span / 2) if opts['--follow'] is not None else ymin

        def P(p):
            h = p[1] - y_left if view == 0 else p[0] - xmid + span / 2
            return (ox + h * scale, cy + head + (zmax - p[2]) * scale)

        d.rectangle([ox, cy + head, ox + tile - 1, cy + head + tile - 1], outline=(60, 60, 60))
        gy = P((0, 0, ground))[1]
        if opts['--follow'] is not None and view == 0:
            g = int(y_left // 50) * 50
            while g < y_left + span:
                gx = P((0, g, 0))[0]
                if ox <= gx < ox + tile:
                    d.line([gx, gy, gx, gy + 6], fill=(150, 150, 150))
                g += 50
        d.line([ox, gy, ox + tile, gy], fill=(110, 90, 60), width=2)
        if opts['--hull'] is not None and view == 0:
            sill = float(opts['--hull'])
            x0 = max(ox, P((0, y_left - 500, 0))[0])
            x1 = min(ox + tile - 1, P((0, 0, 0))[0])
            if x1 > x0:
              d.rectangle([x0, P((0, 0, sill))[1], x1, gy], fill=(70, 70, 78))
        for b, p in f.items():
            pb = par.get(b)
            if pb and pb in f and b != 'root' and pb != 'root':
                d.line([P(f[pb]), P(p)], fill=colour(b), width=2)
        r = P(f['root'])
        d.ellipse([r[0] - 3, r[1] - 3, r[0] + 3, r[1] + 3], fill=(255, 220, 0))
        hd = P(f['head'])
        d.ellipse([hd[0] - 5, hd[1] - 5, hd[0] + 5, hd[1] + 5], outline=(235, 235, 235))
    d.text((cx + 3, cy + 2), f'f{fi} t={fi / data["fps"]:.2f}', fill=(255, 255, 255))
sheet.save(out)
print(out)
