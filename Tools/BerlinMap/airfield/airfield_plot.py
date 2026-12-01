"""Top-down plot of probe.json with PIL (matplotlib is broken against numpy 2 here): heights, actor bounds, instances,
pads, an optional plan (pads + clear polygons). North (world +X) up, east (world +Y) right.
    python airfield_plot.py [probe.json] [out.png] [plan.json]"""
import json, sys, math
from PIL import Image, ImageDraw, ImageFont
src = sys.argv[1] if len(sys.argv) > 1 else 'D:/UE5Projects/RTS_Survival/Saved/BerlinAirfield/probe.json'
out = sys.argv[2] if len(sys.argv) > 2 else 'D:/UE5Projects/RTS_Survival/Saved/BerlinAirfield/plots/probe.png'
plan = json.load(open(sys.argv[3])) if len(sys.argv) > 3 else None
d = json.load(open(src))
cx, cy = d['centre']; H = d['half']; S = 1600
img = Image.new('RGB', (S, S), (255, 255, 255)); dr = ImageDraw.Draw(img)
def px(x, y):
    return ((y - (cy - H)) / (2 * H) * S, S - (x - (cx - H)) / (2 * H) * S)
hs = [v for row in d['heights'] for v in row if v is not None]
lo, hi = min(hs), max(hs)
n = len(d['heights']); cell = S / n
for j, row in enumerate(d['heights']):
    for i, v in enumerate(row):
        if v is None: continue
        t = (v - lo) / max(hi - lo, 1)
        c = (int(150 + 100 * t), int(170 + 70 * t), int(140 + 60 * t))
        x0, y0 = i * cell, S - (j + 1) * cell
        dr.rectangle([x0, y0, x0 + cell, y0 + cell], fill=c)
for k in range(-int(H), int(H) + 1, 1000):
    a = px(cx + k, cy - H); b = px(cx + k, cy + H); dr.line([a, b], fill=(225, 225, 225))
    a = px(cx - H, cy + k); b = px(cx + H, cy + k); dr.line([a, b], fill=(225, 225, 225))
for a in d['actors']:
    cls = a['class']
    if a['ex'] > 4000 or a['ey'] > 4000: continue
    p0 = px(a['bx'] - a['ex'], a['by'] - a['ey']); p1 = px(a['bx'] + a['ex'], a['by'] + a['ey'])
    box = [min(p0[0], p1[0]), min(p0[1], p1[1]), max(p0[0], p1[0]), max(p0[1], p1[1])]
    if cls == 'DecalActor':
        dr.rectangle(box, outline=(150, 150, 150))
        continue
    c = (200, 40, 40) if 'Ruin' in cls else (40, 70, 200) if 'Cover' in cls else (170, 110, 0) if 'Furn' in cls else (0, 170, 0) if a['label'].startswith('AIRPAD') else (60, 60, 60)
    dr.rectangle(box, outline=c, width=2)
    if not a['label'].startswith(('BER_ISM', 'NAVFIX')):
        dr.text((box[0], box[1] - 9), a['label'][:24], fill=c)
for i in d['instances']:
    c = (255, 0, 255) if i['owner'].startswith('FOOT_') else (0, 0, 0) if 'Prop' in i['mesh'] else (255, 130, 0)
    x, y = px(i['x'], i['y']); r = max(i['r'], 40) / (2 * H) * S
    dr.ellipse([x - r, y - r, x + r, y + r], outline=c, width=2)
if plan:
    for p in plan.get('pads', []):
        s = p.get('half', 1050); r = math.radians(p.get('yaw', 0))
        pts = []
        for u, v in [(-s, -s), (s, -s), (s, s), (-s, s)]:
            pts.append(px(p['x'] + u * math.cos(r) - v * math.sin(r), p['y'] + u * math.sin(r) + v * math.cos(r)))
        dr.polygon(pts, outline=(0, 230, 0), width=3)
    for poly in plan.get('clear', []):
        dr.polygon([px(x, y) for x, y in poly], outline=(0, 200, 230), width=2)
dr.text((10, 10), 'centre %.0f %.0f  half %.0f  grid 10 m  heights %.0f..%.0f' % (cx, cy, H, lo, hi), fill=(0, 0, 0))
img.save(out); print('wrote', out)
