"""Measured evidence for owner items 2 (ground) and 3 (town density) on Ger_FrankfurtOder, offline from the pipeline data.

    python fo_metrics.py <tag>   -> Saved/TramMap/<tag>/metrics.json

Item 3 - frontage: both sides of every town street sampled every 2 m; a sample is "lined" when a ruin footprint (sizes
from fo_reach.SIZE) lies within the first 15 m beyond the street edge. Also the longest unlined run along the tram street,
and the share of ruins in the play area with a neighbour within 10 m (wall to wall).
Item 2 - ground: share of the play area covered by street / junction paving, ruin footprints, rubble decals, garden
plots; landscape paint layer means inside the play area, next to the same means for Ger_Berlin (Saved/Berlin/gaps).
"""
import json
import math
import sys
from pathlib import Path

import numpy as np
from shapely.geometry import LineString, Point, Polygon, box
from shapely.ops import unary_union
from shapely.strtree import STRtree

import fo_world as W
import fo_districts as DI
sys.argv = [sys.argv[0], sys.argv[1] if len(sys.argv) > 1 else 'r1']
import fo_dress as FD

TAG = sys.argv[1] if len(sys.argv) > 1 else 'r1'
OUT = W.SAVED / TAG
D = json.loads((OUT / 'dress.json').read_text())
JN = json.loads((OUT / 'junctions.json').read_text())
SIZE = {'E3_CoreRow': (740, 1500), 'B7_WallCore': (640, 800), 'E5_Shell1St': (529, 630), 'E7_HalfHouse': (332, 425),
        'E4_StubRing': (475, 528), 'E6_HeapFin': (480, 530), 'E2_Courtyard': (900, 900), 'E1': (500, 600),
        'B2_Facade2St': (60, 600), 'B3_Facade4St': (60, 600), 'B4_Firewall': (60, 600), 'B6_Stub': (60, 600),
        'B1_Facade1St': (60, 600), 'B5': (60, 600), 'B8_DebrisBed': (500, 600)}
PLAY = box(W.PLAY['xmin'], W.PLAY['ymin'], W.PLAY['xmax'], W.PLAY['ymax'])


def rect(x, y, yaw, sx, sy):
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    return Polygon([(x + c * a - s * b, y + s * a + c * b) for a, b in
                    ((-sx, -sy), (sx, -sy), (sx, sy), (-sx, sy))])    # sx, sy are half-extents (SIZE, decal_size)


LOW = ('E4_StubRing', 'B8_DebrisBed')     # knee-high outlines: not lining (owner: "just foundation outlines")
ruins = []
low = []
for e in D['bps']:
    name = e['bp'].split('/')[-1]
    if 'BP_BerlinRuin_' not in name:
        continue
    k = name.replace('BP_BerlinRuin_', '')
    key = next((s for s in SIZE if k.startswith(s)), None)
    if key:
        sc = e.get('scale', [1, 1, 1])
        r_ = rect(e['x'], e['y'], e['yaw'], SIZE[key][0] * sc[0], SIZE[key][1] * sc[1])
        (low if key in LOW else ruins).append(r_)
tree = STRtree(ruins)
M = {}

# ---- item 3: frontage per street
front = {}
longest_gap_main = 0.0
for sid, (pts, w, kind) in W.STREETS.items():
    if kind == 'track':
        continue
    ls = LineString(pts)
    lined = total = 0
    run = 0.0
    for side in (-1, 1):
        run = 0.0
        for s in np.arange(0.0, ls.length, 200.0):
            p = ls.interpolate(s)
            q = ls.interpolate(min(ls.length, s + 50.0))
            tx, ty = q.x - p.x, q.y - p.y
            tl = math.hypot(tx, ty) or 1.0
            nx, ny = -ty / tl * side, tx / tl * side
            a = (p.x + nx * (w / 2 + 100), p.y + ny * (w / 2 + 100))
            b = (p.x + nx * (w / 2 + 1500), p.y + ny * (w / 2 + 1500))
            probe = LineString([a, b]).buffer(100)
            if not PLAY.contains(Point(*a)):
                continue
            # open by design: plateau + ramps (above the town), the Markt, objective / keep-clear zones, river banks
            if FD.gz(*a) > 300.0 or FD.MARKT.contains(Point(*a)) or FD.KEEP.contains(Point(*a)) or \
                    FD.RIVER.buffer(1500).contains(Point(*a)) or FD.DEPOT_YARD.buffer(600).contains(Point(*a)):
                run = 0.0
                continue
            # junction mouths and cross streets are not gaps
            if any(LineString(op).distance(Point(*a)) < ow / 2 + 200 for osid, (op, ow, ok) in W.STREETS.items()
                   if osid != sid and ok != 'track'):
                run = 0.0
                continue
            total += 1
            hit = any(r.intersects(probe) for r in tree.geometries.take(tree.query(probe)))
            if hit:
                lined += 1
                run = 0.0
            else:
                run += 200.0
                if sid == 'main':
                    longest_gap_main = max(longest_gap_main, run)
                    if run >= longest_gap_main:
                        M['3_longest_unlined_run_at'] = [round(a[0]), round(a[1]), DI.district_at(*a)]
                    dk = DI.district_at(*a) or 'edge'
                    M.setdefault('3_main_gap_by_district_m', {})
                    M['3_main_gap_by_district_m'][dk] = max(M['3_main_gap_by_district_m'].get(dk, 0), run / 100.0)
    if total:
        front[sid] = round(100.0 * lined / total, 1)
M['3_frontage_pct'] = front
M['3_frontage_all_town_pct'] = round(float(np.mean(list(front.values()))), 1)
M['3_longest_unlined_run_tram_street_m'] = round(longest_gap_main / 100.0, 1)
inplay = [r for r in ruins if PLAY.contains(r.centroid)]
near = 0
for r in inplay:
    g = r.buffer(1000)
    if sum(1 for o in tree.geometries.take(tree.query(g)) if o is not r and o.intersects(g)) > 0:
        near += 1
M['3_ruins_in_play'] = len(inplay)
lowin = [r for r in low if PLAY.contains(r.centroid)]
M['3_low_outline_pieces_in_play'] = len(lowin)
M['3_low_outline_share_pct'] = round(100.0 * len(lowin) / max(1, len(lowin) + len(inplay)), 1)
M['3_ruins_with_neighbour_within_10m_pct'] = round(100.0 * near / max(1, len(inplay)), 1)

# ---- item 2: what covers the ground inside the play area
streets = unary_union([LineString(p).buffer(w / 2) for p, w, k in W.STREETS.values()])
plates = unary_union([Polygon([(x + j['at'][0], y + j['at'][1]) for x, y in j['outline']]) for j in JN['junctions']])
paving = unary_union([streets, plates]).intersection(PLAY)
built = unary_union(inplay + lowin).intersection(PLAY)
dec = unary_union([rect(d['x'], d['y'], d['yaw'], d['size'][1], d['size'][2]) for d in D['decals']
                   if PLAY.contains(Point(d['x'], d['y']))]).intersection(PLAY)
gard = [e for e in D['bps'] if 'Garden' in e['group'] or 'BerlinGarden' in e['bp']]
river = W.RIVER_POLY.intersection(PLAY) if hasattr(W, 'RIVER_POLY') else Polygon()
area = PLAY.area
covered = unary_union([paving, built, dec]).area
M['2_play_area_km2'] = round(area / 1e10, 3)
M['2_paved_pct'] = round(100 * paving.area / area, 1)
M['2_ruin_footprint_pct'] = round(100 * built.area / area, 1)
M['2_decal_pct'] = round(100 * dec.area / area, 1)
M['2_paved_or_built_or_decal_pct'] = round(100 * covered / area, 1)
M['2_garden_pieces'] = len(gard)
L = json.loads((OUT / 'layout.json').read_text())
nx = L['landscape']['verts_x']
x0, y0 = L['landscape']['corner']
i0, i1 = int((W.PLAY['xmin'] - x0) / 100), int((W.PLAY['xmax'] - x0) / 100)
j0, j1 = int((W.PLAY['ymin'] - y0) / 100), int((W.PLAY['ymax'] - y0) / 100)
fr = {}
for name, f in L['files']['layers'].items():
    a = np.fromfile(f, np.uint8).reshape(-1, nx)[j0:j1, i0:i1]
    fr[name] = round(float(a.mean() / 255), 3)
M['2_layers_frankfurt_play'] = fr
bl = {}
gaps = W.ROOT / 'Saved/Berlin/gaps'
for f in sorted(gaps.glob('after_Berlin*.r8')):
    bl[f.stem.replace('after_', '')] = round(float(np.fromfile(f, np.uint8).mean() / 255), 3)
M['2_layers_berlin'] = bl
(OUT / 'metrics.json').write_text(json.dumps(M, indent=1))
print(json.dumps(M, indent=1))
