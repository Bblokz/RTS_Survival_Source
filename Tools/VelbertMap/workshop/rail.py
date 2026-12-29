"""Prinz-Wilhelm railway: ballast, sleepers, rails, points, two level crossings, siding. Baked to the terrain heights along plan.RAIL.

    bash bl.sh rail.py [shots] [export] [tag=<name>]     meshes SM_VEL_Rail_00.. ; origins in fbx/rail.json ("origin", map space, cm)
A light old line: rail head 28 cm over the ground, sunk to 4 cm in the crossings, so that tanks cross without sinking into it.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import plan  # noqa: E402
import vel_lib as L  # noqa: E402
from vel_lib import *  # noqa: E402,F401,F403
from vel_lib import _bm  # noqa: E402

CHUNK, G = 36.0, .75
HEAD, LOW = .28, .045
SECTION = [(-.065, -.145), (-.065, -.125), (-.018, -.105), (-.018, -.045), (-.036, -.035), (-.036, 0), (.036, 0), (.036, -.035), (.018, -.045), (.018, -.105), (.065, -.125), (.065, -.145)]


class Line:
    """Points every metre in metres, map space; at(d) = position, forward, right."""

    def __init__(self, pts, z):
        self.p = [Vector((x / 100, y / 100, h / 100)) for (x, y), h in zip(pts, z)]
        self.d = [0.0]
        for a, b in zip(self.p, self.p[1:]):
            self.d.append(self.d[-1] + math.hypot(b.x - a.x, b.y - a.y))
        self.length = self.d[-1]

    def raw(self, d):
        d = clamp(d, 0, self.length - 1e-3)
        k = min(int(d), len(self.d) - 2)
        while self.d[k + 1] < d:
            k += 1
        while self.d[k] > d:
            k -= 1
        return self.p[k].lerp(self.p[k + 1], (d - self.d[k]) / (self.d[k + 1] - self.d[k]))

    def at(self, d):
        a, b = self.raw(d - .8), self.raw(d + .8)
        f = Vector((b.x - a.x, b.y - a.y, 0)).normalized()
        return self.raw(d), f, Vector((f.y, -f.x, 0))                          # right hand of the frame x north, y east: for a line to the east (+y) the right is +x


def sunk(p):
    """0 on the open line, 1 in a level crossing."""
    return max(1 - smooth(6.4, 17.0, abs(p.y * 100 - y) / 100) if p.x < -70 else 0 for y in plan.CROSSINGS)


def head(p):
    return HEAD + (LOW - HEAD) * sunk(p)


def track(m, line, a, b, o, rng, ballast=True, sleepers=True, start=None):
    """One chunk from a to b (metres along the line); o = origin."""
    n = max(2, round((b - a) / 1.5))
    st = [a + (b - a) * i / n for i in range(n + 1)]
    if ballast:
        prof = [(-2.5, -.28), (-1.75, .02), (-1.35, .085), (0, .075), (1.35, .085), (1.75, .02), (2.5, -.28)]
        rows = []
        for d in st:
            p, f, r = line.at(d)
            s = sunk(p)
            rows.append([p + r * (x + .22 * (nz(p + r * x, .9, 3) - .5) * (abs(x) > 1.4)) + UP * ((z + .06 * (nz(p + r * x, 1.3, 9) - .5)) * (1 - s) + (.03 - .30 * (abs(x) > 2)) * s) - o for x, z in prof])
        pts, k = [q for row in rows for q in row], len(prof)
        bm = _bm(pts, [(i * k + j, i * k + j + 1, (i + 1) * k + j + 1, (i + 1) * k + j) for i in range(n) for j in range(k - 1)])
        bm.normal_update()
        if sum(f.normal.z for f in bm.faces) < 0:
            bmesh.ops.reverse_faces(bm, faces=bm.faces)
        m.add(bm, "BALLAST", keep=True)
    if sleepers:
        c, d = 0, a + .34
        while d < b:
            p, f, r = line.at(d)
            s = sunk(p)
            if s < .75:
                w = 1.28 + rng.uniform(-.06, .06) + (.0 if start is None else 0)
                q = p + UP * (.055 + rng.uniform(-.02, .012) - s * .16) - o + f * rng.uniform(-.05, .05)
                rr = (r + f * rng.uniform(-.035, .035)).normalized()
                k = rng.random()
                m.beam(q - rr * w, q + rr * w, .24, .17, "T:grey" if k < .5 else "T:tar" if k < .9 else "T:boards_old", keep=True)
                bms = [cylinder(q + r * (e * G) + UP * .085, q + r * (e * G) + UP * .10, .17, .15, 4) for e in (-1, 1)]
                m.add(merged(bms), "M:cast", keep=True)
            d += .72 + rng.uniform(-.03, .03)
            c += 1
    for e in (-1, 1):
        rings = []
        for d in st:
            p, f, r = line.at(d)
            q = p + r * (e * G) + UP * (head(p) + .006 * math.sin(d * 1.7 + e)) - o
            rings.append([q + r * x + UP * z for x, z in SECTION])
        k = len(SECTION)
        pts = [q for ring in rings for q in ring]
        for lo, hi, tag in ((0, 4, "M:cast"), (4, 5, "M:cast"), (5, 6, "M:bare"), (6, 7, "M:cast"), (7, 11, "M:cast")):
            for i in range(n):
                bm = _bm([pts[(i + u) * k + j] for u in (0, 1) for j in range(lo, hi + 1)], [(j, j + 1, hi - lo + 2 + j, hi - lo + 1 + j) for j in range(hi - lo)])
                bm.normal_update()
                mid = sum((v.co for v in bm.verts), Vector()) / len(bm.verts)
                axis = (rings[i][0] + rings[i][-1] + rings[i + 1][0] + rings[i + 1][-1]) / 4 + UP * .07
                for face in bm.faces:
                    if face.normal.dot(face.calc_center_median() - axis) < 0:
                        face.normal_flip()
                m.add(bm, tag, keep=True)
        for i in range(int(a // 12) + 1, int(b // 12) + 1):                   # fishplates
            p, f, r = line.at(i * 12.0 + e)
            q = p + r * (e * G) + UP * (head(p) - .07) - o
            m.beam(q - f * .28, q + f * .28, .085, .06, "M:cast", keep=True)


def crossing(m, line, y, o, rng):
    """12 m of planks, flush with the ground."""
    d0 = min(range(len(line.p)), key=lambda i: abs(line.p[i].y * 100 - y) + (1e6 if line.p[i].x > -70 else 0))
    c = line.d[d0]
    for x0, x1, n in ((-2.35, -.86, 6), (-.66, .66, 5), (.86, 2.35, 6)):
        for k in range(n):
            u = x0 + (x1 - x0) * (k + .5) / n
            for j in range(3):
                a, b = c - 6 + 4 * j + rng.uniform(.01, .05), c - 2 + 4 * j - rng.uniform(.01, .05)
                p, _f, r = line.at(a)
                q, _g, t = line.at(b)
                z = .005 + rng.uniform(-.012, .012)
                m.beam(p + r * u + UP * z - o, q + t * u + UP * z - o, (x1 - x0) / n - .025, .08, rng.choice(["T:tar", "T:tar", "T:grey", "T:tar", "T:boards_old"]), keep=True)


def lines():
    at, real = plan.ground()
    assert real, "terrain heights missing"
    pts = plan.smooth_line(plan.RAIL)
    main = Line(pts, [at(x, y) for x, y in pts])
    side, s = [], plan.SIDING
    for (x, y) in pts:                                                        # leaves the main line behind the yard and runs beside it
        if s["points"] <= y <= s["y1"]:
            t = smooth(0, 1, (y - s["points"]) / (s["y0"] - s["points"]))
            side.append((x + s["off"] * t, y))
    side = plan.smooth_line(side, passes=6)
    return main, Line(side, [at(x, y) for x, y in side])


def build():
    out, rng = [], random.Random(1846)
    main, side = lines()
    n = math.ceil(main.length / CHUNK)
    index = 0
    for name, line, k in (("Rail", main, n), ("Siding", side, math.ceil(side.length / CHUNK))):
        for i in range(k):
            a, b = line.length * i / k, line.length * (i + 1) / k
            p = line.raw((a + b) / 2)
            o = Vector((round(p.x, 1), round(p.y, 1), round(p.z, 2)))
            m = Model("SM_VEL_%s_%02d" % (name, i), 200 + index)
            m.moss, m.dust = .24, .6
            index += 1
            if name == "Siding" and i == 0:                                    # over the points the main line already has ballast and sleepers
                cut = next(d for d in range(200) if abs(line.at(d)[0].x - main.at(main_at(main, line.at(d)[0].y))[0].x) > 1.9)
                track(m, line, .4, cut, o, rng, False, False)
                track(m, line, cut, b, o, rng)
            else:
                track(m, line, a, b, o, rng)
            if name == "Rail":
                for y in plan.CROSSINGS:
                    q = next((q for q in line.p if abs(q.y * 100 - y) < 60 and q.x < -70), None)
                    if q is not None and line.raw(a).y <= q.y < line.raw(b).y:
                        crossing(m, line, y, o, rng)
            m.extra = dict(origin=[round(o.x * 100, 1), round(o.y * 100, 1), round(o.z * 100, 1)])
            out.append((m, o))
    return out, main, side


def main_at(line, y):
    return line.d[min(range(len(line.p)), key=lambda i: abs(line.p[i].y - y) + (0 if line.p[i].x < -60 else 1e6))]


def run():
    import bpy
    a = sys.argv[sys.argv.index("--") + 1:]
    tag = next((x[4:] for x in a if x.startswith("tag=")), "a")
    L.C.reset()
    models, main, side = build()
    built = [L.finish(m) for m, _o in models]
    json.dump(dict(main=[[round(v * 100, 1) for v in p] for p in main.p], siding=[[round(v * 100, 1) for v in p] for p in side.p], head_cm=HEAD * 100,
                   head_in_crossing_cm=LOW * 100), open(L.OUT + "rail_lines.json", "w"))
    if "shots" in a:
        L.stage(size=60)
        ground = bpy.data.objects["ground"]
        for name, (cx, cy), arm in (("points", (-90.0, -396.0), 20), ("crossing", (-86.5, -296.3), 16), ("yard", (-86, -330), 30)):
            for (o, _h, _i), (_m, org) in zip(built, models):
                o.location = (org.x - cx, -(org.y - cy), org.z)
            ground.location = (0, 0, 0)
            L.shoot(L.OUT + "pics/rail_%s_%s.jpg" % (tag, name), (0, 0, 0), arm, 55, night=name == "yard")
        for (o, _h, _i) in built:
            o.location = (0, 0, 0)
    if "export" in a:
        bpy.ops.wm.save_as_mainfile(filepath="V:/RR_Velbert/blender/workshop/rail.blend", compress=True)
        L.export(built, "rail")


run()
