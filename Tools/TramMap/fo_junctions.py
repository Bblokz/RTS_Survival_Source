"""Junction plates where the Berlin sett lanes meet (owner 2026-12-12: "improve the crossings of roads, especially the
paved roads - connection pieces made specifically to fix roads coming together").

The sett lane (BP_GroundPathSpline_BerlinSett) is a strip texture: U across the lane with a painted gutter, granite kerb
and pavement scraps along both edges, V along it. Where two lanes overlap, one lane's kerbs run straight across the
other street. Each junction therefore gets its own mesh, fitted to its exact arm angles and widths and draped on the
height field:
  core    the carriageway inside the junction, setts in segmental arcs (Segmentbogenpflaster, the usual German
          crossing paving), material MI_FO_SettJunction = the road master with the junction atlas, so dust/damp
          variation matches the lanes
  ribbon  one strip along every kerb line between two arm mouths (rounded corner, or the straight far side of a T),
          mapped with the lane's own texture (MI_GroundPath_BerlinSett, U 0.8275..1 = gutter, kerb, pavement, ragged
          fade), so the painted kerb turns the corner unbroken
The lanes are cut back to the arm mouths (they reach OVERLAP cm under the plate).

build(streets, gz) -> dict(junctions=[...], trims={sid: [(s0, s1), ...]})   (arc-length intervals to remove)
Every junction: id, at, frame yaw, arms, core (verts/tris/uvs), ribbons (verts/tris/uvs), all in cm, world xy relative
to `at`, absolute z.
"""
import math

import numpy as np
from scipy.spatial import Delaunay
from shapely.geometry import LineString, MultiPolygon, Point, Polygon
from shapely.ops import substring, unary_union

PLATE_Z = 23.0            # cm over the ground: under the main lane (26) and the rail heads, over the side lanes (20)
RIBBON_DZ = 1.0           # ribbon over the core
OVERLAP = 40.0            # lanes reach this far under the plate
X_GUTTER, X_KERB, X_CORE = 0.655, 0.74, 0.68      # fractions of the half width (lane texture zones)
TILE = 900.0              # junction atlas: 900 x 900 cm
MAX_ARM = 3000.0
GRID = 100.0


def _poly(g):
    if g.geom_type == 'Polygon':
        return g
    polys = [q for q in getattr(g, 'geoms', []) if q.geom_type == 'Polygon']
    for q in getattr(g, 'geoms', []):
        polys += [r for r in getattr(q, 'geoms', []) if r.geom_type == 'Polygon']
    return max(polys, key=lambda q: q.area)


def corner_radius(hw_a, hw_b):
    return 420.0 if max(hw_a, hw_b) < 600 else 560.0


def _heading(ls, s, sign):
    a = ls.interpolate(max(0.0, min(ls.length, s)))
    b = ls.interpolate(max(0.0, min(ls.length, s + sign * 300.0)))
    return math.atan2(b.y - a.y, b.x - a.x)


def find_nodes(lines, widths):
    """crossings, T-ends on another street, and ends meeting ends -> clusters of (sid, s along the street)"""
    cand = []
    ids = list(lines)
    for i, a in enumerate(ids):
        for b in ids[i + 1:]:
            inter = lines[a].intersection(lines[b])
            pts = [inter] if inter.geom_type == 'Point' else list(getattr(inter, 'geoms', []))
            cand += [(p.x, p.y) for p in pts if p.geom_type == 'Point']
        for end in (Point(lines[a].coords[0]), Point(lines[a].coords[-1])):
            for b in ids:
                if b != a and lines[b].distance(end) < widths[b] * 0.5 + 300.0:
                    q = lines[b].interpolate(lines[b].project(end))
                    cand.append((q.x, q.y))
    clusters = []
    for p in cand:
        for c in clusters:
            if math.hypot(p[0] - c[0][0], p[1] - c[0][1]) < 1500.0:
                c[1].append(p)
                break
        else:
            clusters.append([p, [p]])
    nodes = []
    for _, pts in clusters:
        at = np.mean(pts, axis=0)
        members = []
        for sid, ls in lines.items():
            if ls.distance(Point(*at)) < widths[sid] * 0.5:
                members.append((sid, ls.project(Point(*at))))
        if len(members) >= 2:
            nodes.append((at, members))
    return nodes


def arm_lengths(arms):
    """arms: list of dicts with ang, hw; returns the length each arm needs to hold its corner fillets"""
    order = sorted(range(len(arms)), key=lambda k: arms[k]['ang'])
    need = [0.0] * len(arms)
    for n, i in enumerate(order):
        j = order[(n + 1) % len(order)]
        th = (arms[j]['ang'] - arms[i]['ang']) % (2 * math.pi)
        if len(arms) == 1:
            continue
        a, b = arms[i]['hw'], arms[j]['hw']
        if th > math.radians(165):            # straight side (through street): only the other arm's width
            need[i] = max(need[i], b * 0.5)
            need[j] = max(need[j], a * 0.5)
            continue
        r = corner_radius(a, b) + max(a, b) * (1.0 - X_KERB)
        di = (b + a * math.cos(th)) / math.sin(th)
        dj = (a + b * math.cos(th)) / math.sin(th)
        t = r / math.tan(th / 2)
        need[i] = max(need[i], di + t)
        need[j] = max(need[j], dj + t)
    return [min(MAX_ARM, n + 250.0) for n in need]


def _chains(ring, caps):
    """split a closed ring into the chains between the arm mouth caps; caps = LineStrings (slightly grown)"""
    pts = list(ring.coords)[:-1]
    on = [any(c.distance(Point(p)) < 2.0 for c in caps) for p in pts]
    n = len(pts)
    if all(on) or not any(on):
        return []
    start = next(k for k in range(n) if on[k] and not on[(k + 1) % n])
    chains, cur = [], None
    for m in range(n + 1):
        k = (start + m) % n
        if on[k]:
            if cur is not None and len(cur) >= 1:
                cur.append(pts[k])
                chains.append(cur)
                cur = None
            if not on[(k + 1) % n]:
                cur = [pts[k]]
        elif cur is not None:
            cur.append(pts[k])
    return [c for c in chains if len(c) >= 2 and LineString(c).length > 50.0]


def _resample(chain, step):
    ls = LineString(chain)
    n = max(2, int(math.ceil(ls.length / step)) + 1)
    return [ls.interpolate(ls.length * k / (n - 1)) for k in range(n)]


def _mesh_poly(poly, gz, at, yaw):
    """Delaunay on a 1 m grid + the boundary every 40 cm; uv in the junction frame (arcs across the main arm)"""
    pts = []
    rings = [poly.exterior] + list(poly.interiors)
    for r in rings:
        pts += [(p.x, p.y) for p in _resample(list(r.coords), 40.0)[:-1]]
    x0, y0, x1, y1 = poly.bounds
    inner = poly.buffer(-25.0)
    for gx in np.arange(x0 - x0 % GRID, x1 + GRID, GRID):
        for gy in np.arange(y0 - y0 % GRID, y1 + GRID, GRID):
            if inner.contains(Point(gx, gy)):
                pts.append((gx, gy))
    P = np.array(pts)
    tri = Delaunay(P)
    keep = [t for t in tri.simplices if poly.buffer(1.0).contains(Point(*P[t].mean(axis=0)))]
    c, s = math.cos(-yaw), math.sin(-yaw)
    verts, uvs = [], []
    for x, y in P:
        lx, ly = (x - at[0]) * c - (y - at[1]) * s, (x - at[0]) * s + (y - at[1]) * c
        verts.append([round(x - at[0], 1), round(y - at[1], 1), round(gz(x, y) + PLATE_Z, 1)])
        uvs.append([round(ly / TILE, 5), round(lx / TILE, 5)])
    tris = [_ccw(P, [int(t[0]), int(t[1]), int(t[2])]) for t in keep]
    return dict(verts=verts, uvs=uvs, tris=tris)


def _ccw(P, t):
    a, b, c = P[t[0]], P[t[1]], P[t[2]]
    cross = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
    return t if cross > 0 else [t[0], t[2], t[1]]


def _ribbon(chain, hw0, hw1, w0, w1, gz, at, inside):
    """strip along a kerb chain: offsets from the gutter (x 0.655) to the lane edge (x 1.0), lane-texture uv"""
    samples = _resample(chain, 40.0)
    ls = LineString([(p.x, p.y) for p in samples])
    L = ls.length
    verts, uvs, tris = [], [], []
    xs = [X_GUTTER, 0.70, X_KERB, 0.80, 0.90, 1.0]
    v_acc = 0.0
    for k, p in enumerate(samples):
        f = (k / (len(samples) - 1))
        hw, w = hw0 + (hw1 - hw0) * f, w0 + (w1 - w0) * f
        a = samples[max(0, k - 1)]
        b = samples[min(len(samples) - 1, k + 1)]
        tx, ty = b.x - a.x, b.y - a.y
        tl = math.hypot(tx, ty) or 1.0
        nx, ny = -ty / tl, tx / tl
        # outward = away from the carriageway
        if inside.contains(Point(p.x + nx * 30.0, p.y + ny * 30.0)):
            nx, ny = -nx, -ny
        if k:
            v_acc += math.hypot(p.x - samples[k - 1].x, p.y - samples[k - 1].y) / (3.6 * w)
        for x in xs:
            d = (x - X_KERB) * hw
            px, py = p.x + nx * d, p.y + ny * d
            verts.append([round(px - at[0], 1), round(py - at[1], 1), round(gz(px, py) + PLATE_Z + RIBBON_DZ, 1)])
            uvs.append([round(0.5 + 0.5 * x, 5), round(v_acc, 5)])
    n = len(xs)
    P2 = [(v[0], v[1]) for v in verts]
    for k in range(len(samples) - 1):
        for m in range(n - 1):
            a, b, c, d = k * n + m, k * n + m + 1, (k + 1) * n + m, (k + 1) * n + m + 1
            tris += [_ccw(P2, [a, c, b]), _ccw(P2, [b, c, d])]
    return dict(verts=verts, uvs=uvs, tris=tris, length=round(L, 1))


def _merge(iv, gap=0.0):
    iv = sorted(iv)
    out = []
    for a, b in iv:
        if out and a <= out[-1][1] + gap:
            out[-1] = (out[-1][0], max(out[-1][1], b))
        else:
            out.append((a, b))
    return out


def _node_arms(lines, widths, members):
    arms, tails = [], []
    for sid, s in members:
        ls = lines[sid]
        for sign in (-1, 1):
            room = s if sign < 0 else ls.length - s
            if room > 600.0:
                arms.append(dict(sid=sid, s=s, sign=sign, ang=_heading(ls, s, sign), hw=widths[sid] * 0.5,
                                 w=widths[sid], room=room))
            elif room > 0.0:
                tails.append((sid, (0.0, s) if sign < 0 else (s, ls.length)))     # street ends inside the plate
    need = arm_lengths(arms) if len(arms) >= 2 else []
    iv = {}
    for a, L in zip(arms, need):
        a['len'] = min(L, a['room'] - 50.0)
        iv.setdefault(a['sid'], []).append(tuple(sorted((a['s'], a['s'] + a['sign'] * a['len']))))
    for sid, t in tails:
        iv.setdefault(sid, []).append(t)
    return arms, {sid: _merge(v) for sid, v in iv.items()}


def _close(parts, rr):
    return _poly(unary_union(parts).buffer(rr, join_style=1).buffer(-rr, join_style=1))


def build(streets, gz, forbid=None):
    """streets: {sid: (points, full width)} - only sett lanes. Junctions whose plates touch are merged into one piece
    (the tram street has two forks 40 m apart)."""
    lines = {sid: LineString(pts) for sid, (pts, w) in streets.items()}
    widths = {sid: w for sid, (pts, w) in streets.items()}
    raw = []
    for at, members in find_nodes(lines, widths):
        arms, iv = _node_arms(lines, widths, members)
        if len(arms) >= 2:
            shape = unary_union([substring(lines[sid], a, b).buffer(widths[sid] * 0.5, cap_style=2)
                                 for sid, v in iv.items() for a, b in v])
            raw.append(dict(at=at, arms=arms, iv=iv, shape=shape))
    # group touching junctions (union-find)
    parent = list(range(len(raw)))
    def root(k):
        while parent[k] != k:
            k = parent[k]
        return k
    for a in range(len(raw)):
        for b in range(a + 1, len(raw)):
            if raw[a]['shape'].buffer(150.0).intersects(raw[b]['shape']):
                parent[root(a)] = root(b)
    groups = {}
    for k in range(len(raw)):
        groups.setdefault(root(k), []).append(raw[k])
    out, trims = [], {sid: [] for sid in streets}
    for grp in groups.values():
        arms = [a for g in grp for a in g['arms']]
        at = np.mean([g['at'] for g in grp], axis=0)
        main = max(arms, key=lambda a: a['w'])
        yaw = main['ang']
        iv = {}
        for g in grp:
            for sid, v in g['iv'].items():
                iv.setdefault(sid, []).extend(v)
        core_parts, kerb_parts, outer_parts, caps, mouths = [], [], [], [], []
        for sid, v in iv.items():
            ls, hw = lines[sid], widths[sid] * 0.5
            for s0, s1 in _merge(v, gap=300.0):
                seg = substring(ls, s0, s1)
                core_parts.append(seg.buffer(hw * X_CORE, cap_style=2))
                kerb_parts.append(seg.buffer(hw * X_KERB, cap_style=2))
                outer_parts.append(seg.buffer(hw, cap_style=2))
                c = list(seg.coords)
                for end, (p, q), cut in ((s0, (c[1], c[0]), (s0 + OVERLAP, None)), (s1, (c[-2], c[-1]), (None, s1 - OVERLAP))):
                    if end < 1.0 or end > ls.length - 1.0:
                        continue                         # the street itself ends here: no mouth
                    th = math.atan2(q[1] - p[1], q[0] - p[0])
                    ex, ey = -math.sin(th), math.cos(th)
                    caps.append(LineString([(q[0] - ex * hw * 1.2, q[1] - ey * hw * 1.2),
                                            (q[0] + ex * hw * 1.2, q[1] + ey * hw * 1.2)]))
                    mouths.append(dict(sid=sid, at=[round(q[0], 1), round(q[1], 1)], hw=hw, w=widths[sid]))
                trims[sid].append((s0 + OVERLAP if s0 >= 1.0 else 0.0, s1 - OVERLAP if s1 <= ls.length - 1.0 else ls.length))
        hw_max = max(a['hw'] for a in arms)
        r = corner_radius(hw_max, min(a['hw'] for a in arms))
        kerb = _close(kerb_parts, r)
        core = _poly(_close(core_parts, r + hw_max * (X_KERB - X_CORE)).union(unary_union(core_parts)))
        core = _poly(core.intersection(_close(outer_parts, r)))
        if forbid is not None:
            core = _poly(core.difference(forbid))
        ribbons = []
        for ch in _chains(kerb.exterior, caps):
            m0 = min(mouths, key=lambda m: Point(m['at']).distance(Point(ch[0])))
            m1 = min(mouths, key=lambda m: Point(m['at']).distance(Point(ch[-1])))
            rb = _ribbon(ch, m0['hw'], m1['hw'], m0['w'], m1['w'], gz, at, kerb)
            if forbid is not None:
                vs = rb['verts']
                rb['tris'] = [t for t in rb['tris'] if not forbid.contains(Point(
                    sum(vs[k][0] for k in t) / 3 + at[0], sum(vs[k][1] for k in t) / 3 + at[1]))]
            if rb['tris']:
                ribbons.append(rb)
        out.append(dict(id='J%02d' % len(out), at=[round(at[0], 1), round(at[1], 1)], yaw=round(math.degrees(yaw), 2),
                        z=round(gz(*at), 1), streets=sorted(iv), mouths=mouths, merged=len(grp),
                        core=_mesh_poly(core, gz, at, yaw), ribbons=ribbons,
                        outline=[[round(x - at[0], 1), round(y - at[1], 1)] for x, y in kerb.exterior.coords]))
    for sid in trims:
        trims[sid] = _merge(trims[sid])
    return dict(junctions=out, trims=trims)


def cut(ls, intervals, min_len=150.0):
    """the parts of a LineString outside the trimmed arc-length intervals"""
    keep, s = [], 0.0
    for a, b in intervals:
        if a - s > min_len:
            keep.append(substring(ls, s, a))
        s = max(s, b)
    if ls.length - s > min_len:
        keep.append(substring(ls, s, ls.length))
    return keep
