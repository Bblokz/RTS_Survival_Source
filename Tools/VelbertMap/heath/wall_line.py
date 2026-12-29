"""Rock walls of Ger_Velbert, step 1: the lip lines of hills, ravines and ramp flanks, and the chain of wall pieces along them.

    python wall_line.py      -> V:/RR_Velbert/heath/wall_line.json, wall_chain.json, wall_plan.png
Unreal axes, cm. A run is walked so that the low side lies to the right (+Y of a piece whose +X points along the run).
The pieces are those of gen_walls.py: a start pivot on the lip, length along the arc, bend in degrees (+ = towards the low side).
"""
import json
import math
import random

import numpy as np
from shapely.geometry import LineString, Point, Polygon, box
from shapely.ops import unary_union

ROOT = 'D:/UE5Projects/RTS_Survival/'
OUT = 'V:/RR_Velbert/heath/'
LAY = json.load(open(ROOT + 'MapDesigner/MissionIdeas/decoy/decoy_C.layout.json'))
PADS = {p['id']: Polygon(p['polygon']) for p in LAY['elevation']['pads']}
RAMPS = {f['id']: f for f in LAY['features'] if f['kind'] == 'ramp'}
FAR_X, FAR_Y = 33000, 41250             # the ground goes on behind the play area
RAVINE_OUT = 350                        # the lip lies this far outside the bed outline of the layout
R_MIN = 700                             # no tighter curve than this
# length, bend: the same table as gen_walls.py
SHAPES = [(1200, 0), (900, 0), (600, 0), (800, 22.5), (800, -22.5), (800, 45), (800, -45)]


def smooth(poly, r=R_MIN):
    p = poly.buffer(r, 24).buffer(-2 * r, 24).buffer(r, 24)
    return max(p.geoms, key=lambda g: g.area) if p.geom_type == 'MultiPolygon' else p


def stretch(poly, axis, sign, frm, to):
    """The part of a polygon that touches the play edge is drawn out to the end of the ground."""
    pts = [(p[0], p[1]) for p in poly.exterior.coords[:-1]]
    return Polygon([tuple((to if (i == axis and sign * c > sign * frm) else c) for i, c in enumerate(p)) for p in pts]).buffer(0)


def outlines():
    west = stretch(PADS['pad_6'], 1, -1, -37000, -FAR_Y - 500)
    hill1 = unary_union([PADS['pad'].buffer(60), PADS['pad_7'].buffer(60), west.buffer(60)]).buffer(-60)
    east = stretch(PADS['pad_3'], 1, 1, 37000, FAR_Y + 500)
    spur = PADS['pad_8']
    rav = {}
    for k, reg in (('pad_4', 'ravine1'), ('pad_5', 'ravine2')):
        c = next(r for r in LAY['regions'] if r['id'] == reg)['line']
        ext = []
        for (p, q) in ((c[0], c[3]), (c[-1], c[-4])):               # straight on behind the play area
            d = math.hypot(p[0] - q[0], p[1] - q[1])
            ext.append((p[0] + (p[0] - q[0]) / d * 6000, p[1] + (p[1] - q[1]) / d * 6000))
        rav[k] = unary_union([PADS[k].buffer(RAVINE_OUT), LineString([c[0], ext[0]]).buffer(1200 + RAVINE_OUT), LineString([c[-1], ext[1]]).buffer(1200 + RAVINE_OUT)])
    east_lip = LineString([p for p in rav['pad_4'].exterior.coords if p[1] > rav['pad_4'].intersection(box(p[0] - 1, -9e4, p[0] + 1, 9e4)).centroid.y])
    way = rav['pad_4'].intersection(east_lip.buffer(1500))          # the bed stays open beside the spur: 15 m from lip to lip
    spur = spur.difference(way.buffer(170))                         # the spur stands on a ledge of 1.7 m above the ravine wall
    void1 = rav['pad_4'].difference(PADS['pad_8'].buffer(170)).union(way)
    return {'hill1': (smooth(hill1), 1, 900), 'hill2': (smooth(PADS['pad_2']), 1, 900), 'hill3': (smooth(east), 1, 900), 'spur2': (smooth(spur, 500), 1, 900),
            'ravine1': (smooth(void1), -1, 0), 'ravine2': (smooth(rav['pad_5']), -1, 0)}


def top_at(name, x, y):
    if name != 'hill1':
        return 900.0 if name[0] in 'hs' else 0.0
    d = PADS['pad_7'].distance(Point(x, y)) if PADS['pad_6'].distance(Point(x, y)) < 900 else 0          # stump hill 1000, blended over 15 m
    west = PADS['pad_6'].distance(Point(x, y)) < 900 or y < -30000
    return 900.0 + 100.0 * min(1, d / 1500) if west else 900.0


def low_right(pts, poly, solid):
    """Turns a line so that the low side lies to its right (right of +x is +y in Unreal)."""
    a, b = np.array(pts[len(pts) // 2]), np.array(pts[len(pts) // 2 + 1])
    t = (b - a) / np.linalg.norm(b - a)
    q = (a + b) / 2 + np.array([-t[1], t[0]]) * 150
    out = not poly.contains(Point(q))
    return pts if out == (solid > 0) else pts[::-1]


AB = json.load(open('V:/RR_Velbert/bridges/abutments.json'))       # package Bridges: what stands in the openings


def strip(a, b, left, right):
    """Band along a -> b: `right` cm on the +Y side of the walk, `left` cm on the other."""
    a, b = np.array(a, float), np.array(b, float)
    t = (b - a) / np.linalg.norm(b - a)
    n = np.array([-t[1], t[0]])
    return Polygon([a - n * left, b - n * left, b + n * right, a + n * right])


def runs():
    res = []
    hill_cut, rav_cut = [], []
    for k, f in RAMPS.items():
        if k[0] == 'r':                                # retaining walls of Bridges stand 6.6 to 8.6 m beside the axis
            hill_cut.append(strip(*f['ends'], 790, 790))
        elif k[0] == 's':                              # wall of Bridges to 4.4 m; on the south side the hill lies back to 7.5 m
            (ax, ay), (bx, by) = f['ends']
            south_right = (bx - ax) * 0 + (by - ay) < 0        # normal of the walk is (-ty, tx): it looks south when ty > 0
            south_right = by > ay
            hill_cut.append(strip(*f['ends'], 440 if south_right else 750, 750 if south_right else 440))
    for c in AB['crossings']:
        a, b = c['ends_world']
        rav_cut.append(strip(a, b, c['body_width_m'] * 50 + 480, c['body_width_m'] * 50 + 480))
    cut_h, cut_r = unary_union(hill_cut), unary_union(rav_cut)
    frame = box(-FAR_X, -FAR_Y, FAR_X, FAR_Y)
    for name, (poly, solid, top) in outlines().items():
        line = LineString(poly.exterior.coords).intersection(frame)
        blocks = cut_h if solid > 0 else cut_r
        line = line.difference(blocks)
        parts = list(line.geoms) if hasattr(line, 'geoms') else [line]
        ring = Point(parts[0].coords[0]).distance(Point(parts[-1].coords[-1])) < 1 and len(parts) > 1
        if ring:                                       # the ring's own start is no end
            parts[0] = LineString(list(parts[-1].coords) + list(parts[0].coords)[1:])
            parts.pop()
        for i, p in enumerate(parts):
            if p.length < 500:
                continue
            pts = low_right([tuple(c) for c in p.coords], poly, solid)
            res.append(dict(id='%s_%d' % (name, i), kind='hill' if solid > 0 else 'ravine', pts=pts, closed=p.is_ring))
    return res


def ramp_z(k, x, y):
    f = RAMPS[k]
    a, b = np.array(f['ends'][0], float), np.array(f['ends'][1], float)
    t = float(np.dot(np.array([x, y]) - a, b - a) / np.dot(b - a, b - a))
    return 900.0 * min(1, max(0, t))


def chain(pts, closed, rng, scale=1.0, beam_n=48):
    """Beam search: pieces end to end along the line; small turns between pieces are allowed, the pieces' ends overlap.
    scale stretches all lengths a little, so that a run ends where it should."""
    line = LineString(pts)
    L = line.length
    n = int(L / 20) + 1
    S = np.linspace(0, L, n)
    Q = np.array([line.interpolate(s).coords[0] for s in S])
    T = np.gradient(Q, axis=0)
    H = np.unwrap(np.arctan2(T[:, 1], T[:, 0]))
    combos = [(W, bend, turn) for W, bend in SHAPES for turn in (-12, -8, -4, 0, 4, 8, 12)]
    W = np.array([c[0] for c in combos], float) * scale
    B = np.radians([c[1] for c in combos])
    U = np.radians([c[2] for c in combos])
    with np.errstate(divide='ignore', invalid='ignore'):
        r = np.where(B != 0, W / np.where(B != 0, B, 1), 0)
    LX, LY = np.where(B != 0, r * np.sin(B), W), np.where(B != 0, r * (1 - np.cos(B)), 0)
    fix = np.radians(np.abs([c[2] for c in combos])) ** 2 * 16 + np.where(B != 0, 0.3, 0) + np.array([{1200: 0, 900: 0.1, 800: 0, 600: 0.45}[c[0]] for c in combos])
    nr = np.random.default_rng(rng.randrange(1 << 30))
    beam = [(0.0, Q[0][0], Q[0][1], H[0], 0.0, None)]
    done = []
    while beam:
        nxt = []
        for node in beam:
            cost, x, y, h, s, _ = node
            h0 = h + (U if node[5] else 0 * U)
            nx, ny = x + LX * np.cos(h0) - LY * np.sin(h0), y + LX * np.sin(h0) + LY * np.cos(h0)
            i0 = int(s / L * (n - 1))
            w = slice(max(0, i0), min(n, i0 + 75))
            D = np.hypot(Q[w][None, :, 0] - nx[:, None], Q[w][None, :, 1] - ny[:, None])
            j = D.argmin(1) + w.start
            e = D.min(1) / 100
            over = np.maximum(0, s + W - L) / 100
            mj = np.minimum(n - 1, (i0 + j) // 2)
            mid = np.hypot(Q[mj, 0] - (x + nx) / 2, Q[mj, 1] - (y + ny) / 2) / 100
            dh = np.abs((h0 + B - H[j] + np.pi) % (2 * np.pi) - np.pi)
            c = cost + e * e * 1.2 + mid * mid * 0.35 + (dh * 3) ** 2 + fix + nr.random(len(W)) * 0.25 + over * over * 0.6
            s2 = np.where(j >= n - 2, L, S[j])
            ok = (s2 > s + 250)
            for q in np.nonzero(ok)[0]:
                if (combos[q][2] and not node[5]):
                    continue
                item = (float(c[q]), float(nx[q]), float(ny[q]), float(h0[q] + B[q]), float(s2[q]), (node[5], (x, y, float(h0[q]), combos[q][0], combos[q][1])))
                if item[4] > L - 330:
                    done.append((item[0] + 3 * math.hypot(nx[q] - Q[-1][0], ny[q] - Q[-1][1]) / 100, item))
                else:
                    nxt.append(item)
        seen, beam = set(), []
        for it in sorted(nxt, key=lambda i: i[0] / max(1, i[4])):
            key = (round(it[4] / 120), round(it[3] * 8))
            if key in seen:
                continue
            seen.add(key)
            beam.append(it)
            if len(beam) >= beam_n:
                break
    if not done:
        return None
    c, item = min(done, key=lambda d: d[0])
    seq, node = [], item[5]
    while node:
        seq.append(node[1])
        node = node[0]
    end = math.hypot(item[1] - Q[-1][0], item[2] - Q[-1][1])
    return c, end, seq[::-1]


def main():
    rng = random.Random(1941)
    rr = runs()
    out_runs, pieces = [], []
    for r in rr:
        tries = [(chain(r['pts'], r['closed'], rng, k), k) for k in (1.0, 0.98, 1.02, 0.96, 1.04)]
        (cost, end, seq), k = min((t for t in tries if t[0]), key=lambda t: t[0][0])
        seq = [(x, y, h, W * k, bend) for x, y, h, W, bend in seq]
        print('%-16s %6.0f m  %3d pieces  scale %.2f  end off %.0f cm  cost %.1f' % (r['id'], LineString(r['pts']).length / 100, len(seq), k, end, cost), flush=True)
        lip = []
        for x, y, h, W, bend in seq:
            for i in range(5):
                a = math.radians(bend) * i / 4
                if bend:
                    q = W / math.radians(bend)
                    lx, ly = q * math.sin(a), q * (1 - math.cos(a))
                else:
                    lx, ly = W * i / 4, 0
                lip.append((x + lx * math.cos(h) - ly * math.sin(h), y + lx * math.sin(h) + ly * math.cos(h)))
        zf = (lambda x, y: ramp_z(r['ramp'], x, y)) if r['kind'] == 'flank' else (lambda x, y: top_at(r['id'].split('_')[0], x, y))
        tops = [round(zf(*p), 1) for p in lip]
        foot = -800 if r['kind'] == 'ravine' else 0
        out_runs.append(dict(id=r['id'], kind=r['kind'], closed=r['closed'], foot_z=foot, lip=[[round(p[0], 1), round(p[1], 1), z] for p, z in zip(lip, tops)]))
        for i, (x, y, h, W, bend) in enumerate(seq):
            z0, z1 = tops[i * 5], tops[i * 5 + 4]
            mid = lip[i * 5 + 2]
            pieces.append(dict(run=r['id'], kind=r['kind'], i=i, x=round(x, 1), y=round(y, 1), z=z0, yaw=round(math.degrees(h), 2), len=round(W / k), scale=k, bend=bend,
                               pitch=round(math.degrees(math.atan2(z1 - z0, W)), 2) if r['kind'] == 'flank' else 0.0,  first=i == 0 and not r['closed'], last=i == len(seq) - 1 and not r['closed'], play=bool(abs(mid[0]) < 30600 and abs(mid[1]) < 38100)))
    json.dump(dict(units='cm, Unreal axes; the low side lies to the right of each run (+Y of a frame whose +X points along it)', runs=out_runs), open(OUT + 'wall_line.json', 'w'))
    json.dump(pieces, open(OUT + 'wall_chain.json', 'w'), indent=0)
    from collections import Counter
    print(len(pieces), 'pieces', Counter((p['len'], p['bend']) for p in pieces), Counter(p['kind'] for p in pieces), 'length m', round(sum(p['len'] for p in pieces) / 100))
    picture(rr, out_runs, pieces)


def picture(rr, out_runs, pieces):
    from PIL import Image, ImageDraw
    k = 1 / 30
    im = Image.new('RGB', (int(2 * FAR_Y * k), int(2 * FAR_X * k)), (90, 92, 70))
    d = ImageDraw.Draw(im)
    P = lambda x, y: ((y + FAR_Y) * k, (FAR_X - x) * k)
    for f in RAMPS.values():
        d.line([P(*f['ends'][0]), P(*f['ends'][1])], fill=(150, 130, 90), width=int(f['width'] * k))
    for r in rr:
        d.line([P(*p) for p in r['pts']], fill=(255, 230, 60), width=1)
    for r in out_runs:
        q = [P(p[0], p[1]) for p in r['lip']]
        d.line(q, fill={'hill': (255, 120, 60), 'ravine': (90, 170, 255), 'flank': (255, 80, 220)}[r['kind']], width=3)
    for p in pieces:
        x, y = P(p['x'], p['y'])
        d.ellipse([x - 3, y - 3, x + 3, y + 3], fill=(255, 255, 255))
        a = math.radians(p['yaw'])
        e = P(p['x'] - 200 * math.sin(a), p['y'] + 200 * math.cos(a))
        d.line([x, y, *e], fill=(0, 0, 0))
    b = [P(30000, -37500), P(-30000, 37500)]
    d.rectangle([b[0], b[1]], outline=(255, 0, 0))
    im.save(OUT + 'wall_plan.png')


if __name__ == '__main__':
    main()
