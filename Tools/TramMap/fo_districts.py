"""Ger_FrankfurtOder round 10 (owner 2026-12-21: "the quadrants look too similar and are too crowded ... each quadrant
should have a specific purpose and look different ... paths so infantry can go through the ruins ... less is more").

Owner picks 2026-12-21: district plan A (Saved/TramMap/districts_plan_A.png) and infantry paths style A (rubble trails:
3 m trodden trails through the blocks, a gap in the frontage at each end, tank blockers where a trail leaves a street).

Districts are the faces of the street network (polygonized from fo_world's streets, the hill foot, the river bank and
the play frame), merged and split by hand. Each has one config read by fo_dress (how much frontage, which pieces,
back-lot houses, garden walls, trees) and by fo_terrain (ground paint accent). The tram street keeps its built-up
frontage where it runs (owner rounds 2, 5, 9); the thinning is behind it and on the side streets.
"""
import math

import numpy as np
from shapely.geometry import LineString, Point, Polygon, box
from shapely.ops import polygonize, unary_union
from shapely.prepared import prep

import fo_world as W


def _faces():
    P = W.PLAY
    frame = box(P['xmin'], P['ymin'], P['xmax'], P['ymax'])

    def ext(pts, e=900.0):
        p = np.asarray(pts, float)
        a = p[0] + (p[0] - p[1]) / np.linalg.norm(p[0] - p[1]) * e
        b = p[-1] + (p[-1] - p[-2]) / np.linalg.norm(p[-1] - p[-2]) * e
        return LineString([tuple(a)] + [tuple(q) for q in p] + [tuple(b)])

    lines = [ext(p) for p, w, k in W.STREETS.values()]
    xs = np.arange(P['xmin'] - 3000, P['xmax'] + 3000, 200.0)
    lines.append(LineString(list(zip(xs, W.scarp_mid(xs) + 2000.0))))
    lines.append(LineString(list(zip(xs, W.river_centre(xs) - W.river_half(xs) - 800.0))))
    lines.append(frame.exterior)
    U = unary_union([ln.intersection(frame.buffer(1)) for ln in lines])
    faces = sorted([f for f in polygonize(U) if f.area > 1.5e6], key=lambda f: f.centroid.y)

    def at(x, y):
        return next(f for f in faces if f.contains(Point(x, y)))
    return at


_at = _faces()
_F = dict(plateau_s=_at(-10500, -30000), plateau_n=_at(7000, -26000), foot=_at(4200, -17500),
          altstadt=_at(2500, -8300), sliver_a=_at(12600, -6900), markt=_at(4800, 900), north=_at(17800, 1000),
          sliver_b=_at(12800, 8600), sliver_c=_at(4100, 11000), south=_at(-10100, 500), bridge_n=_at(8400, 16400),
          south_strip=_at(-17800, 8200))
_FORGE = Polygon(W.rect_pts(W.REG['forge_meadow']['rect'], 1200.0)).union(Polygon(W.REG['meadows']['polygon']))
_S = _F['south_strip']
POLYS = {
    'bahnhofsberg': unary_union([_F['plateau_s'], _F['plateau_n']]),
    'schussfeld': _F['foot'],
    'altstadt': unary_union([_F['altstadt'], _F['sliver_a']]),
    'markt': unary_union([_F['markt'], _F['sliver_b'], _F['sliver_c']]),
    'speicher': _F['north'],
    'kirchviertel': _F['south'],
    'depot': _S.intersection(box(-30000, -40000, 30000, 3000)),
    'meadows': _S.intersection(box(-30000, 3000, -6000, 40000)).union(_FORGE.intersection(_S)),
    'brueckenkopf': unary_union([_F['bridge_n'], _S.intersection(box(-6000, 3000, 30000, 40000))]).difference(_FORGE),
}
_PREP = {k: prep(v) for k, v in POLYS.items()}

# frontage: share of each side street's building line that keeps houses (the rest stays open ground);
# main: the same for the tram street (the spine); menu: piece weights (None = the street kind's menu);
# interior_p: chance per 14 m grid point of a back-lot house; garden_p: chance a house gets its garden walls;
# tree_p: chance per street-tree slot; gapfill: fill frontage gaps of 5 m+ with smaller houses / rubble plots
_LOW = [('E4', 2.0), ('E6', 1.6), ('E5', 1.2), ('E7', 0.6)]
CFG = {
    'bahnhofsberg': dict(frontage=0.25, main=0.3, menu=_LOW, interior_p=0.0, garden_p=0.0, tree_p=0.3, gapfill=False),
    'schussfeld': dict(frontage=0.22, main=0.35, menu=_LOW, interior_p=0.0, garden_p=0.0, tree_p=0.15, gapfill=False),
    'altstadt': dict(frontage=1.0, main=1.0, menu=None, interior_p=0.85, garden_p=0.35, tree_p=0.35, gapfill=True),
    'markt': dict(frontage=0.75, main=0.95, menu=None, interior_p=0.0, garden_p=0.0, tree_p=0.3, gapfill=False),
    'speicher': dict(frontage=0.05, main=0.3, menu=[('E3', 2.0), ('B7', 2.0), ('BPLOT', 1.0)], interior_p=0.0,
                     garden_p=0.0, tree_p=0.0, gapfill=False),
    'kirchviertel': dict(frontage=0.6, main=0.9, menu=[('E5', 2.0), ('E7', 2.0), ('BPLOT', 1.2), ('E4', 0.6)],
                         interior_p=0.12, garden_p=0.5, tree_p=0.9, gapfill=False),
    'depot': dict(frontage=0.4, main=0.9, menu=[('B7', 1.5), ('E5', 1.5), ('E4', 1.0)], interior_p=0.0, garden_p=0.0,
                  tree_p=0.0, gapfill=False),
    'meadows': dict(frontage=0.15, main=0.4, menu=_LOW, interior_p=0.0, garden_p=0.0, tree_p=0.2, gapfill=False),
    'brueckenkopf': dict(frontage=0.6, main=0.9, menu=[('BPLOT', 2.0), ('E5', 2.0), ('E7', 1.2), ('E6', 0.8),
                                                         ('E4', 0.8)], interior_p=0.0, garden_p=0.0, tree_p=0.15,
                         gapfill=False),
}
# outside every district: the backdrop beyond the play edges and the east bank, left as round 8 had them (garden walls
# thinned: they were 3,605 pieces, twice the houses)
EDGE = dict(frontage=1.0, main=1.0, menu=None, interior_p=0.7, garden_p=0.3, tree_p=0.45, gapfill=True)


def district_at(x, y):
    p = Point(x, y)
    for k, pp in _PREP.items():
        if pp.contains(p):
            return k
    return None


def cfg_at(x, y):
    k = district_at(x, y)
    return CFG[k] if k else EDGE


# ------------------------------------------------------------------------------------------------ infantry trails
# rubble trails (owner pick A): waypoints in metres (x north, y east); the ends are carried on to the nearest street
# edge. Two cross the Altstadt (east-west and north-south), one runs from the north road to the Markt, two cross the
# Kirchviertel (one along the churchyard), two run through the Brueckenkopf ruins.
TRAIL_W = 300.0
TANKPROOF_DISTRICTS = ('altstadt', 'markt')     # trails lined with tank blockers end to end
_TRAILS_M = {
    'alt_ew': ('altstadt', [(40, -139), (34, -118), (46, -97), (38, -72), (42, -52)]),
    'alt_ns': ('altstadt', [(150, -112), (128, -106), (100, -100), (75, -96), (50, -93), (20, -90), (-10, -92),
                            (-40, -88), (-62, -84), (-72, -82)]),
    'markt_n': ('markt', [(146, 22), (122, 14), (98, 26), (74, 18), (46, 22)]),
    'kirche_w': ('kirchviertel', [(-80, -64), (-98, -55), (-120, -63), (-144, -60)]),
    'kirche_hof': ('kirchviertel', [(-38, 30), (-52, 42), (-76, 46), (-102, 44), (-126, 50), (-150, 52)]),
    'bk_n': ('brueckenkopf', [(116, 214), (100, 224), (86, 233), (74, 246)]),
    'bk_s': ('brueckenkopf', [(38, 168), (20, 188), (2, 212), (-18, 236), (-40, 258)]),
}


def _street_lines():
    return {sid: (LineString(p), w) for sid, (p, w, k) in W.STREETS.items()}


def _carry_to_street(pts, end):
    """extend the trail from its end point to the edge of the nearest street (so the mouth meets the kerb). The mouth
    goes on the kerb that faces the trail's next waypoint: a waypoint inside the street is replaced, never crossed
    (a trail across the street would lay its tank-blocker strip across the carriageway)"""
    q = Point(*pts[end])
    inner = np.array(pts[1] if end == 0 else pts[-2])
    sid, (ln, w) = min(_street_lines().items(), key=lambda kv: kv[1][0].distance(q))
    s = ln.project(q)
    c = ln.interpolate(s)
    a, b = ln.interpolate(max(0.0, s - 100.0)), ln.interpolate(min(ln.length, s + 100.0))
    t = np.array([b.x - a.x, b.y - a.y])
    t /= np.linalg.norm(t)
    nrm = np.array([-t[1], t[0]])
    side = 1.0 if np.dot(inner - np.array([c.x, c.y]), nrm) >= 0.0 else -1.0
    edge = tuple(np.array([c.x, c.y]) + nrm * side * (w / 2.0 - 50.0))
    d = q.distance(c)
    if d < w / 2.0:
        pts = [edge] + pts[1:] if end == 0 else pts[:-1] + [edge]
    elif d < w / 2.0 + 2500.0:
        pts = pts + [edge] if end == -1 else [edge] + pts
    return pts, sid


def trails():
    out = {}
    for tid, (dist, pm) in _TRAILS_M.items():
        pts = [(x * 100.0, y * 100.0) for x, y in pm]
        pts, s0 = _carry_to_street(pts, 0)
        pts, s1 = _carry_to_street(pts, -1)
        smooth = W.fillet(pts, 900.0, 120.0)
        out[tid] = dict(district=dist, pts=smooth, streets=(s0, s1))
    return out


TRAILS = trails()
TRAIL_LINES = {k: LineString(t['pts']) for k, t in TRAILS.items()}
TRAIL_KEEP = unary_union([ln.buffer(TRAIL_W / 2.0 + 120.0) for ln in TRAIL_LINES.values()])


def trail_length_m(tid):
    return TRAIL_LINES[tid].length / 100.0


# ------------------------------------------------------------------------------------------------ shell craters
# extra terrain craters (bowl + rim, fo_terrain) per district: the razed Schussfeld is pocked, the Brueckenkopf took the
# barrage, the churchyard a few hits. Kept off streets (12 m), trails, objectives and each other.
_CRATER_N = {'schussfeld': 10, 'brueckenkopf': 6, 'kirchviertel': 3, 'speicher': 3}


def _craters():
    import random
    rng = random.Random(2112)
    streets = W.street_union(1200.0)
    keep = unary_union([g for g, _ in W.keep_zones()] + [TRAIL_KEEP.buffer(300.0), streets])
    out = []
    for dist, n in _CRATER_N.items():
        poly = POLYS[dist].buffer(-600.0)
        x0, y0, x1, y1 = poly.bounds
        got = 0
        for _ in range(4000):
            if got >= n:
                break
            r = rng.uniform(450.0, 850.0)
            x, y = rng.uniform(x0, x1), rng.uniform(y0, y1)
            c = Point(x, y)
            if not poly.contains(c) or keep.intersects(c.buffer(r * 1.4)):
                continue
            if abs(float(W.scarp_mid(x)) - y) < W.STEP_RUN + W.BENCH_W:      # not on the hill face
                continue
            if any(math.hypot(x - a, y - b) < (r + rb) * 1.6 for a, b, rb, _ in out):
                continue
            out.append((round(x), round(y), round(r), dist))
            got += 1
    return out


CRATERS = _craters()


if __name__ == '__main__':
    for k, v in POLYS.items():
        print(k, round(v.area / 1e4), 'm2', v.geom_type)
    for k, t in TRAILS.items():
        print(k, t['district'], round(trail_length_m(k)), 'm', t['streets'])
