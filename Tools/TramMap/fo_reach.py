"""Offline reach check of a Ger_FrankfurtOder dressing (no editor): rasterises terrain slope, water, the retaining
walls, ruins, garden walls, heaps, kit meshes and the tank blockers on a 1 m grid and flood-fills per agent.

    python fo_reach.py <tag>      -> Saved/TramMap/<tag>/reach.json + reach.png (red = tank blocked, black = all)

Asserts (exit 1 on fail):
  tank   from HQ: depot, all 4 charges, forge spawn, shield entry, garrisons reachable with both ramps open
  tank   with both ramp corridors closed: HQ plateau cut off from the town (the face is tank-proof)
  inf    from HQ: everything above + hill face climbable (a point on the bench reached with ramps closed)
"""
import json
import math
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

import fo_world as W
import fo_districts as DI

TAG = sys.argv[1] if len(sys.argv) > 1 else 'r1'
OUT = Path(__file__).resolve().parents[3] / 'Saved/TramMap' / TAG
D = json.loads((OUT / 'dress.json').read_text())
WL = json.loads((OUT / 'walls.json').read_text())
nx, ny = W.LAND['verts_x'], W.LAND['verts_y']
X0, Y0 = W.LAND['corner']
h = (np.fromfile(OUT / 'terrain.r16', dtype='<u2').reshape(ny, nx).astype(np.float64) - 32768.0) / 1.28   # [y, x]
H = h.T                                                                                                    # [x, y]
gx, gy = np.gradient(H, 100.0)
slope = np.degrees(np.arctan(np.hypot(gx, gy)))
MAX_SLOPE = 44.0
water_deep = H < W.WATER_Z - 60.0           # deeper than 60 cm under the water plane (bridge dam / fords stay dry)
# bridge deck: walkable whatever is under it
deck = Image.new('L', (ny, nx), 0)
dd = ImageDraw.Draw(deck)


def ij(x, y):
    return ((y - Y0) / 100.0, (x - X0) / 100.0)          # PIL (col, row) = (y, x)


def rect_pts(x, y, yaw, sx, sy):
    a = math.radians(yaw)
    ca, sa = math.cos(a), math.sin(a)
    return [ij(x + ca * u - sa * v, y + sa * u + ca * v) for u, v in ((-sx, -sy), (sx, -sy), (sx, sy), (-sx, sy))]


ax = math.degrees(W.BRIDGE_ANGLE)
dd.polygon(rect_pts(W.BRIDGE_AT[0], W.BRIDGE_AT[1], ax, 3800, 700), fill=1)
deck = np.array(deck).astype(bool)
ground_ok = (slope <= MAX_SLOPE) & ~water_deep
ground_ok |= deck

both = Image.new('L', (ny, nx), 0)          # blocks every agent
tank = Image.new('L', (ny, nx), 0)          # blocks tanks only
db, dt = ImageDraw.Draw(both), ImageDraw.Draw(tank)
# round 11: half sizes + centre offsets come from fo_detail (measured with fo_probe.py); a facade is its wall, not the
# loose rubble toe in its bounds
from fo_detail import COVER, SIZE as FULL  # noqa: E402
SIZE = dict(FULL)
for k_ in ('B1_Facade1St', 'B2_Facade2St', 'B3_Facade4St', 'B4_Firewall', 'B6_Stub'):
    SIZE[k_] = (60, 650, 0, 0)
SIZE['G1_GardenArch'] = (40, 160, 0, 0)
CRUSH = ('BerlinFurn', 'OldCar', 'CrushablePole', 'DryScrub', 'FarmFence')        # any tank drives over / through these
SOLID = {'DestroyedT34': (440, 160), 'DestroyedPzIII': (324, 253), 'Dest_Bus': (645, 171), 'Dest_Container': (133, 613),
         'ConcreteBarrier': (50, 138), 'CMT_10': (826, 460), 'CMT_11': (221, 44), 'CMT_12': (221, 160), 'CMT_13': (48, 48)}


def rect_off(e, sx, sy, ox, oy):
    a = math.radians(e['yaw'])
    return rect_pts(e['x'] + math.cos(a) * ox - math.sin(a) * oy, e['y'] + math.sin(a) * ox + math.cos(a) * oy, e['yaw'], sx, sy)


for e in D['bps']:
    name = e['bp'].split('/')[-1]
    sc = e.get('scale', [1, 1, 1])
    big = next((s for s in SOLID if s in name), None)
    if 'BP_BerlinRuin_' in name:
        k = name.replace('BP_BerlinRuin_', '')
        key = next((s for s in SIZE if k.startswith(s)), None)
        if key and key != 'G1_GardenArch':
            sx, sy, ox, oy = SIZE[key]
            db.polygon(rect_off(e, sx * sc[0], sy * sc[1], ox * sc[0], oy * sc[1]), fill=1)
        elif key:                                    # two piers with a 2.4 m passage: infantry only
            for oy in (-160, 160):
                db.polygon(rect_off(e, 40, 40, 0, oy), fill=1)
            dt.polygon(rect_off(e, 40, 200, 0, 0), fill=1)
    elif any(k in name for k in CRUSH):
        continue
    elif big:
        db.polygon(rect_off(e, SOLID[big][0], SOLID[big][1], 0, 0), fill=1)
    elif 'BP_BerlinCover_' in name:
        hx, hy = COVER[name.replace('BP_BerlinCover_', '')]
        dt.polygon(rect_off(e, hx, hy, 0, 0), fill=1)
    elif 'Garden' in name:
        db.polygon(rect_pts(e['x'], e['y'], e['yaw'], 200 * sc[0] * (2 if 'Long' in name else 1), 30), fill=1)
    elif 'Heap' in name or 'Cover' in name:
        r = 220 * sc[0]
        dt.ellipse([ij(e['x'] - r, e['y'] - r), ij(e['x'] + r, e['y'] + r)], fill=1)
    elif 'Hedgehog' in name:
        dt.ellipse([ij(e['x'] - 120, e['y'] - 120), ij(e['x'] + 120, e['y'] + 120)], fill=1)
    elif 'BP_Berlin_Brewery' in name:          # round 10 district pieces (bounds from the Berlin import report)
        hx, hy = (1257, 1242) if 'Hall' in name else (1665, 1731)
        db.polygon(rect_pts(e['x'], e['y'], e['yaw'], hx, hy), fill=1)
    elif 'BP_CMT_' in name:
        db.polygon(rect_pts(e['x'], e['y'], e['yaw'], 140, 190), fill=1)
    elif 'BarbedWire' in name:
        db.polygon(rect_pts(e['x'], e['y'], e['yaw'], 650 if 'Long' in name else 200, 40), fill=1)
    elif 'FenceWire' in name:
        db.polygon(rect_pts(e['x'], e['y'], e['yaw'], 500, 20), fill=1)
for m in D['meshes']:
    if 'ext' in m and m['collision'] and 'Bridge' not in m['mesh']:
        if 'DepotHall' in m['mesh']:
            # walls only (the hall is entered through its doors on +X)
            ex, ey = m['ext']
            a = math.radians(m['yaw'])
            for (u0, v0, u1, v1) in ((-ex, -ey, ex, -ey), (-ex, ey, ex, ey), (-ex, -ey, -ex, ey)):
                cx, cy = (u0 + u1) / 2, (v0 + v1) / 2
                db.polygon(rect_pts(m['x'] + math.cos(a) * cx - math.sin(a) * cy, m['y'] + math.sin(a) * cx + math.cos(a) * cy,
                                    m['yaw'], max(30, abs(u1 - u0) / 2), max(30, abs(v1 - v0) / 2)), fill=1)
            for dy in (-1100, -310, 310, 1100):          # front wall piers between the 3 doors
                lx, ly = ex, dy * (ey / 1100)
                db.polygon(rect_pts(m['x'] + math.cos(a) * lx - math.sin(a) * ly, m['y'] + math.sin(a) * lx + math.cos(a) * ly,
                                    m['yaw'], 30, 80), fill=1)
        else:
            db.polygon(rect_pts(m['x'], m['y'], m['yaw'], m['ext'][0], m['ext'][1]), fill=1)
for w in WL['ramp_walls'] + WL['scarp_walls']:
    db.line([ij(p[0], p[1]) for p in w['pts']], fill=1, width=1)
for v in D['volumes']:
    dt.polygon(rect_pts(v['x'], v['y'], v['yaw'], v['scale'][0] * 32, v['scale'][1] * 32), fill=1)
both = np.array(both).astype(bool)
tankb = np.array(tank).astype(bool) | both

ramp_closed = Image.new('L', (ny, nx), 0)
dr = ImageDraw.Draw(ramp_closed)
from shapely.geometry import LineString  # noqa: E402
for rid, rp in W.RAMPS.items():
    ls = LineString(W.STREETS[rp['street']][0])
    s = np.arange(rp['s0'] - 600, rp['s1'] + 1, 100.0)
    pts = [ls.interpolate(v) for v in s]
    dr.line([ij(p.x, p.y) for p in pts], fill=1, width=int(rp['width'] / 100 + 14))
ramp_closed = np.array(ramp_closed).astype(bool)


def free_space(blocked, radius_m):
    if radius_m <= 0:
        return ~blocked
    st = ndimage.generate_binary_structure(2, 1)
    return ~ndimage.binary_dilation(blocked, st, iterations=radius_m)


def flood(free, start):
    lab, _ = ndimage.label(free)
    i, j = int(round((start[0] - X0) / 100)), int(round((start[1] - Y0) / 100))
    l = lab[i, j]
    return lab == l if l else np.zeros_like(free)


def reached(region, p, tol_m=6):
    i, j = int(round((p[0] - X0) / 100)), int(round((p[1] - Y0) / 100))
    return bool(region[max(0, i - tol_m):i + tol_m + 1, max(0, j - tol_m):j + tol_m + 1].any())


F = W.FEAT
targets = {'depot': F['depot']['at'], 'forge_spawn': F['forge_spawn']['at'], 'shield_entry': F['shield_entry']['at']}
targets.update({'charge_%d' % k: F['charge_%d' % k]['at'] for k in range(1, 5)})
targets.update({k: F[k]['at'] for k in F if k.startswith('g_') or k.startswith('sub_') or k.startswith('stop_')})
HQ = F['hq']['at']
tank_free = free_space(~ground_ok | tankb, 3)
inf_free = free_space(~ground_ok | both, 1)
tank_open = flood(tank_free, HQ)
tank_shut = flood(tank_free & ~ramp_closed, HQ)
inf_open = flood(inf_free, HQ)
inf_shut = flood(inf_free & ~ramp_closed, HQ)
res = {'tank_open': {k: reached(tank_open, p) for k, p in targets.items()},
       'inf_open': {k: reached(inf_open, p) for k, p in targets.items()},
       'tank_shut_reaches_town': {k: reached(tank_shut, p) for k, p in targets.items()},
       'inf_shut_reaches_town': {k: reached(inf_shut, p) for k, p in targets.items()}}
fails = []
fails += ['tank cannot reach ' + k for k, v in res['tank_open'].items() if not v]
fails += ['infantry cannot reach ' + k for k, v in res['inf_open'].items() if not v]
fails += ['tank leaks down the face to ' + k for k, v in res['tank_shut_reaches_town'].items() if v]
# round 10: every infantry trail is walkable end to end inside its own 5 m corridor
res['trails'] = {}
for tid, t in DI.TRAILS.items():
    cor = Image.new('L', (ny, nx), 0)
    ImageDraw.Draw(cor).line([ij(x, y) for x, y in t['pts']], fill=1, width=5)
    cor = np.array(cor).astype(bool) & inf_free
    a, b = t['pts'][0], t['pts'][-1]

    lab, _ = ndimage.label(cor)
    la = lab[max(0, int(round((a[0] - X0) / 100)) - 3):int(round((a[0] - X0) / 100)) + 4,
             max(0, int(round((a[1] - Y0) / 100)) - 3):int(round((a[1] - Y0) / 100)) + 4]
    lb = lab[max(0, int(round((b[0] - X0) / 100)) - 3):int(round((b[0] - X0) / 100)) + 4,
             max(0, int(round((b[1] - Y0) / 100)) - 3):int(round((b[1] - Y0) / 100)) + 4]
    ok = bool(set(la[la > 0].ravel()) & set(lb[lb > 0].ravel()))
    cl = Image.new('L', (ny, nx), 0)
    ImageDraw.Draw(cl).line([ij(x, y) for x, y in t['pts']], fill=1, width=1)
    cl = np.array(cl).astype(bool)
    # share of the centre line a tank from the HQ can reach (dilated: the tank footprint covers +-3 m)
    tank_near = ndimage.binary_dilation(tank_open, iterations=3)
    res['trails'][tid] = dict(ok=ok, length_m=round(DI.trail_length_m(tid)),
                              tank_share=round(float((cl & tank_near).sum()) / max(1, int(cl.sum())), 2))
    if not ok:
        fails.append('infantry cannot walk trail ' + tid)
if not res['inf_shut_reaches_town']['depot']:
    fails.append('infantry cannot climb the face (ramps closed)')
res['fails'] = fails
res['areas_km2'] = {k: round(float(v.sum()) / 1e6, 3) for k, v in
                    (('tank_open', tank_open), ('tank_shut', tank_shut), ('inf_open', inf_open))}
(OUT / 'reach.json').write_text(json.dumps(res, indent=1))
# picture: north up
img = np.full((nx, ny, 3), 255, np.uint8)
img[tank_open] = (200, 230, 200)
img[inf_open & ~tank_open] = (240, 220, 150)
img[tankb & ~both] = (230, 60, 60)
img[both] = (0, 0, 0)
img[~ground_ok] = np.minimum(img[~ground_ok], (120, 140, 200))
img[ramp_closed] = (img[ramp_closed] * 0.7).astype(np.uint8)
im = Image.fromarray(img[::-1])
drw = ImageDraw.Draw(im)
for k, p in list(targets.items()) + [('HQ', HQ)]:
    c, r = (p[1] - Y0) / 100, nx - 1 - (p[0] - X0) / 100
    drw.ellipse([c - 6, r - 6, c + 6, r + 6], outline=(255, 0, 255), width=3)
im.save(OUT / 'reach.png')
print(json.dumps({'fails': fails, 'areas_km2': res['areas_km2']}, indent=1))
sys.exit(1 if fails else 0)
