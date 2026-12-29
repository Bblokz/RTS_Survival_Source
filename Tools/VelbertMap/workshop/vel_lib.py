"""Shared builder of the workshop models (Blender 5, headless). Solids and booleans come from pai_common.py (Paris landmarks).

Authored in the Unreal frame: metres, +X north, +Y east, +Z up; Y is mirrored in finish(). A tag decides texture and UV:
  STONE BRICK INFILL SLATE PANTILE FELT BALLAST SCRAP RUBBLE FLOOR MUD   tiles (metres per repeat in TILES)
  T:<lane> M:<lane>                                                      lane sheets Timber and Metal: grain along the longest edge
  P:<cell> G:<cell>                                                      atlas; G is the glowing copy of the material
Vertex colour: R soot and occlusion, G moss, B dust and dried mud (read by M_VEL_Works).
"""
import json
import math
import os
import random
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector, noise
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisArcInvalides", "V:/RR_Velbert/terrain"]
import pai_common as C  # noqa: E402
from pai_common import (_bm, arch_poly, blob, box, cbox, clamp, cylinder, frame, merged, nz, prism, revolve, smooth, tube)  # noqa: E402,F401

OUT, TEX = "V:/RR_Velbert/workshop/", "V:/RR_Velbert/workshop/tex/T_VEL_WS_%s_%s.png"
TILES = {"STONE": ("Stone", 6.0), "BRICK": ("Brick", 4.8), "INFILL": ("Infill", 4.0), "SLATE": ("Slate", 6.0), "PANTILE": ("Pantile", 4.8), "FELT": ("Felt", 5.0),
         "BALLAST": ("Ballast", 3.0), "SCRAP": ("Scrap", 2.4), "RUBBLE": ("Rubble", 3.0), "FLOOR": ("Floor", 6.0), "MUD": ("Mud", 3.0), "SETTS": ("Setts", 3.3)}
LANES = {"T": ("Timber", {"tar": (0, .125), "grey": (.125, .25), "boards_old": (.25, .5), "boards_new": (.5, .75), "green": (.75, .875), "char": (.875, 1.0)}),
         "M": ("Metal", {"tin_rust": (0, .25), "tin_grey": (.25, .5), "plate_paint": (.5, .625), "plate_primer": (.625, .75), "bare": (.75, .8125), "cast": (.8125, .875), "tank": (.875, 1.0)})}
LANE_M = 3.2
CELLS = ["glass_dark", "glass_lit", "cover_board", "cover_crack", "canvas_olive", "canvas_grey", "sign_gate", "sign_smoke",
         "track", "chequer", "paint_white", "crate", "lamp", "tarpaper", "soot", "chart"]
C.TAGS[:] = list(TILES) + [k + ":" + n for k, (_s, d) in LANES.items() for n in d] + ["P:" + c for c in CELLS] + ["G:" + c for c in CELLS]
C.T.clear()
C.T.update({n: i for i, n in enumerate(C.TAGS)})


def slot_of(tag):
    if tag in TILES:
        return "M_VEL_" + TILES[tag][0]
    return "M_VEL_" + (LANES[tag[0]][0] if tag[0] in LANES else "Atlas" if tag[0] == "P" else "Glow")


SLOT_ORDER = ["M_VEL_" + n for n in ("Stone", "Brick", "Infill", "Slate", "Pantile", "Felt", "Timber", "Metal", "Atlas", "Floor", "Rubble", "Ballast", "Scrap", "Mud", "Setts", "Glow")]
UP = Vector((0, 0, 1))


# ------------------------------------------------------------------ model
class Part:
    __slots__ = ("bm", "tag", "slice", "keep", "curved", "fit")

    def __init__(self, bm, tag, slice_, keep, fit):
        self.bm, self.tag, self.slice, self.keep, self.curved, self.fit = bm, tag, slice_, keep, False, fit


class Model(C.Model):
    def __init__(self, name, seed=1, broken="STONE"):
        super().__init__(name, seed)
        self.broken, self.smoke = broken, []                                  # smoke: (centre, radius, strength), darkens
        self.moss, self.dust, self.runs = 0.5, 0.3, []                         # runs: (x, y, width, length, kind) down the south (-x) or north slope

    def add(self, bm, tag, slice=0.0, keep=False, fit=False):
        """fit: atlas pictures fill the whole face."""
        for f in bm.faces:
            f.material_index = C.T[tag]
        p = Part(bm, tag, slice, keep, fit)
        self.parts.append(p)
        return p

    def damage(self, bm, centre=None, radius=0.0, soot=0.6, only=None):
        for f in bm.faces:
            f.material_index = C.T[self.broken]
        self.cuts.append((bm, only))
        if centre is not None:
            self.wounds.append((Vector(centre), radius, soot))

    def beam(self, p0, p1, w=0.2, h=0.24, tag="T:tar", keep=False, slice=0.0):
        self.add(beam(p0, p1, w, h), tag, slice, keep)

    def quad(self, pts, tag, out):
        bm = _bm(pts, [(0, 1, 2, 3)])
        bm.normal_update()
        for f in bm.faces:
            if f.normal.dot(Vector(out)) < 0:
                f.normal_flip()
        self.add(bm, tag, keep=True, fit=True)

    def rubble(self, cx, cy, rx, ry, h, seed, stones="STONE", yaw=0.0, wood=4, sheet="M:tin_rust"):
        """Heap with its own stones, broken beams and bent sheets."""
        rng = random.Random(seed)
        n0 = len(self.parts)
        C.Model.heap(self, cx, cy, rx, ry, h, seed, yaw, n=11, blocks=.55, block=(.62, .42, .34))
        for p in self.parts[n0 + 1:]:
            p.tag = stones
            for f in p.bm.faces:
                f.material_index = C.T[stones]
        for _ in range(wood):
            a, d = rng.uniform(0, 6.28), rng.uniform(.1, .75)
            x, y, l = cx + rx * d * math.cos(a), cy + ry * d * math.sin(a), rng.uniform(1.4, 3.6)
            z = h * (1 - d) * .8
            b = rng.uniform(0, 6.28)
            self.beam((x, y, z), (x + l * math.cos(b), y + l * math.sin(b), z + rng.uniform(-.25, .55) * l), .18, .2, rng.choice(["T:char", "T:char", "T:grey"]), keep=True)
        for _ in range(wood // 3):
            a, d = rng.uniform(0, 6.28), rng.uniform(.1, .7)
            self.add(cbox((cx + rx * d * math.cos(a), cy + ry * d * math.sin(a), h * (1 - d) * .8 + .15), (rng.uniform(1.0, 2.0), .9, .03), rng.uniform(0, 6), rng.uniform(-.5, .5), rng.uniform(-.4, .4)), sheet, keep=True)


def beam(p0, p1, w=0.2, h=0.24):
    """Squared timber or section from p0 to p1; h is the upright side."""
    p0, p1 = Vector(p0), Vector(p1)
    d = (p1 - p0).normalized()
    side = d.cross(UP) if abs(d.z) < .98 else Vector((1, 0, 0))
    side.normalize()
    top = side.cross(d).normalized()
    pts = [p + side * (a * w / 2) + top * (b * h / 2) for p in (p0, p1) for a in (-1, 1) for b in (-1, 1)]
    return _bm(pts, [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)])


def lbox(F, s0, s1, w0, w1, z0, z1):
    """Box in the frame of a wall: s along, w outwards, z up."""
    return box((s0, w0, z0), (s1, w1, z1), F)


# ------------------------------------------------------------------ roofs
class Slope:
    """Roof face between the eave a-b and the ridge c-d (c above a). u along, v up."""

    def __init__(self, a, b, c, d, sag=0.0, seed=0.0, rough=0.05):
        self.a, self.b, self.c, self.d = (Vector(p) for p in (a, b, c, d))
        self.sag, self.seed, self.rough = sag, seed, rough
        self.w, self.h = (self.b - self.a).length, (self.c - self.a).length
        self.n0 = (self.b - self.a).cross(self.c - self.a).normalized()
        if self.n0.z < 0:
            self.n0.negate()

    def at(self, u, v, lift=0.0):
        p = (self.a * (1 - u) + self.b * u) * (1 - v) + (self.c * (1 - u) + self.d * u) * v
        s = self.sag * (math.sin(math.pi * clamp(u)) ** 2 * (.35 + .65 * v) + .35 * math.sin(u * 9.1 + self.seed) * v)
        s += self.rough * 2 * noise.noise(Vector((u * self.w * .45 + self.seed, v * self.h * .5, self.seed)))
        return p - UP * s + self.n0 * lift

    def box(self, u0, u1, v0, v1, h0, h1, skew=0.0):
        pts = [self.at(u + skew * (v - v0), v, h) for u in (u0, u1) for v in (v0, v1) for h in (h0, h1)]
        return _bm(pts, [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)])


def slab(m, S, tag, cell=1.5, t=0.16, keep=None, under="T:boards_old", rim="T:grey", lift=None, base=0.0, area=(0, 1, 0, 1), jag=0.0, seed=1):
    """Roof skin with thickness. keep(u, v) False = the cell has fallen in. jag moves the inner corners (metres)."""
    u0, u1, v0, v1 = area
    nu, nv = max(1, round(S.w * (u1 - u0) / cell)), max(1, round(S.h * (v1 - v0) / cell))
    rng = random.Random(seed)
    jit = {(i, j): (rng.uniform(-jag, jag) / S.w if 0 < i < nu else 0, rng.uniform(-jag, jag) / S.h if 0 < j < nv else 0) for i in range(nu + 1) for j in range(nv + 1)}
    ok = {(i, j) for i in range(nu) for j in range(nv) if keep is None or keep(u0 + (u1 - u0) * (i + .5) / nu, v0 + (v1 - v0) * (j + .5) / nv)}
    rest, ok = set(ok), set()                                                 # a scrap of roof without neighbours would hang in the air
    while rest:
        todo, isle = [rest.pop()], set()
        while todo:
            i, j = todo.pop()
            isle.add((i, j))
            for q in ((i + 1, j), (i - 1, j), (i, j + 1), (i, j - 1)):
                if q in rest:
                    rest.discard(q)
                    todo.append(q)
        if keep is None or len(isle) > 3:
            ok |= isle
    bm, top, low = bmesh.new(), {}, {}

    def uv(i, j):
        a, b = jit[i, j]
        return u0 + (u1 - u0) * i / nu + a, v0 + (v1 - v0) * j / nv + b

    def vert(store, i, j, h):
        if (i, j) not in store:
            u, v = uv(i, j)
            store[i, j] = bm.verts.new(S.at(u, v, base + h + (lift(u, v) if lift else 0)))
        return store[i, j]
    tg, un, ri = C.T[tag], C.T[under], C.T[rim]
    for i, j in ok:
        c = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]
        f = bm.faces.new([vert(top, *k, t) for k in c])
        g = bm.faces.new([vert(low, *k, 0) for k in reversed(c)])
        f.material_index, g.material_index = tg, un
        for (di, dj), (p, q) in zip([(0, -1), (1, 0), (0, 1), (-1, 0)], [(0, 1), (1, 2), (2, 3), (3, 0)]):
            if (i + di, j + dj) not in ok:
                e = bm.faces.new([vert(low, *c[p], 0), vert(low, *c[q], 0), vert(top, *c[q], t), vert(top, *c[p], t)])
                e.material_index = ri
    bm.normal_update()
    if ok:
        up = sum(f.normal.dot(S.n0) for f in bm.faces if f.material_index == tg)
        if up < 0:
            bmesh.ops.reverse_faces(bm, faces=bm.faces)
    p = Part(bm, tag, 0.0, True, False)
    m.parts.append(p)
    return p


def patch(m, S, kind, u0, u1, v0, v1, seed=1, base=0.17):
    """A repair on a roof: tin, plate, boards or tarp. u, v in shares of the slope."""
    rng = random.Random(seed)
    w, h = (u1 - u0) * S.w, (v1 - v0) * S.h
    if kind in ("tin", "tin_grey"):
        nx, ny = max(1, round(w / .95)), max(1, round(h / 1.7))
        for j in range(ny):
            for i in range(nx):
                if nx * ny > 4 and rng.random() < (.5 if i in (0, nx - 1) and j in (0, ny - 1) else .16 if i in (0, nx - 1) or j in (0, ny - 1) else 0):
                    continue
                a, b = u0 + (u1 - u0) * i / nx, v0 + (v1 - v0) * j / ny
                ju, jv = rng.uniform(-.10, .10) / S.w, rng.uniform(-.30, .30) / S.h
                z = base + .02 + .045 * ((i % 2) + (j % 2) * .5) + rng.uniform(0, .03)
                m.add(S.box(a + ju, a + ju + 1.02 / S.w, b + jv, b + jv + (h / ny + .16) / S.h, z, z + .035, rng.uniform(-.045, .045)), "M:tin_rust" if rng.random() < (.65 if kind == "tin" else .15) else "M:tin_grey", keep=True)
    elif kind == "plate":
        nx, ny = max(1, round(w / 1.9)), max(1, round(h / 1.35))
        for j in range(ny):
            for i in range(nx):
                a, b = u0 + (u1 - u0) * i / nx + rng.uniform(-.14, .14) / S.w, v0 + (v1 - v0) * j / ny + rng.uniform(-.2, .2) / S.h
                if nx * ny > 3 and i == 0 and j == ny - 1:
                    continue
                z = base + .03 + .05 * ((i + j) % 2)
                m.add(S.box(a, a + (w / nx * 1.04) / S.w, b, b + (h / ny * 1.05) / S.h, z, z + .06), rng.choice(["M:plate_primer", "M:plate_primer", "M:tank", "M:plate_paint"]), keep=True)
        for i in range(nx + 1):                                                # straps welded over the joints
            a = u0 + (u1 - u0) * i / nx
            m.add(S.box(a - .05 / S.w, a + .05 / S.w, v0 - .1 / S.h, v1 + .1 / S.h, base + .1, base + .16), "M:bare" if i % 2 else "M:cast", keep=True)
    elif kind == "boards":
        n = max(2, round(h / .24))
        for j in range(n):
            b, e0, e1 = v0 + (v1 - v0) * j / n, rng.uniform(-.8, .3) / S.w, rng.uniform(-.3, .8) / S.w
            m.add(S.box(u0 + e0, u1 + e1, b, b + .225 / S.h, base + .01 + .02 * (j % 2), base + .05 + .02 * (j % 2), rng.uniform(-.03, .03)), rng.choice(["T:boards_new", "T:boards_old", "T:boards_old", "T:grey"]), keep=True)
        for a in (u0 + .2 / S.w, (u0 + u1) / 2, u1 - .2 / S.w):
            m.add(S.box(a - .05 / S.w, a + .05 / S.w, v0, v1, base + .07, base + .13), "T:grey", keep=True)
    m.runs.append((S, (u0 + u1) / 2, v0, w * .55, "rust" if kind in ("tin", "plate") else "soot"))
    if kind.startswith("tarp"):                                              # tarpaulin with ropes and stones on the hem
        off = seed * 3.1
        slab(m, S, "P:canvas_olive" if kind == "tarp" else "P:canvas_grey", .5, .03, None, "P:canvas_grey", "P:canvas_grey",
             lambda u, v: .10 + .16 * nz((u * S.w, v * S.h, off), 1.1) + .10 * abs(math.sin(u * S.w * 1.7 + off)), base, (u0, u1, v0, v1), .10, seed)
        m.parts[-1].fit = "area"
        for k in range(max(2, round(w / 1.3))):
            u = u0 + (u1 - u0) * (k + .5) / max(2, round(w / 1.3))
            m.add(tube([S.at(u, v0 - .5 / S.h, base + .03), S.at(u + .1 / S.w, v0, base + .3), S.at(u, v1, base + .3)], .02, 4), "T:grey", keep=True)
        for k in range(max(2, round(w / .9))):
            u = u0 + (u1 - u0) * (k + rng.random()) / max(2, round(w / .9))
            m.add(m.block(S.at(clamp(u, .01, .99), v0 + .1 / S.h, base + .28), (.34, .26, .2), rng, .3), "STONE", keep=True)


def shards(m, x, y, rx, ry, h, tag, count, seed, size=(.55, .4, .035)):
    """Loose pieces of a roof lying on a heap: slates, tiles, sheets."""
    rng, bms = random.Random(seed * 13 + 5), []
    for _ in range(count):
        a, d = rng.uniform(0, 6.28), math.sqrt(rng.random()) * 1.05
        k = rng.uniform(.6, 1.7)
        bms.append(cbox((x + rx * d * math.cos(a), y + ry * d * math.sin(a), h * max(0, 1 - d) ** .85 + .12), (size[0] * k, size[1] * k, size[2]), rng.uniform(0, 6.28), rng.uniform(-.45, .45), rng.uniform(-.45, .45)))
    m.add(merged(bms), tag, keep=True)


def ridge(m, S, tag="SLATE", r=0.17, step=0.62, skip=0.05, keep=None, seed=3):
    """Half-round ridge tiles along the top of a slope, none quite straight, some lost."""
    rng, n = random.Random(seed), max(1, round(S.w / step))
    bms = []
    for i in range(n):
        u = (i + .5) / n
        if rng.random() < skip or (keep and not keep(u, 1.0)):
            continue
        a, b = S.at(i / n, 1.0) + UP * (.10 + rng.uniform(-.02, .02)), S.at((i + 1.08) / n, 1.0) + UP * (.13 + rng.uniform(-.02, .02))
        bms.append(cylinder(a, b, r * rng.uniform(.95, 1.05), r * 1.08, 7))
    if bms:
        m.add(merged(bms), tag, keep=True)


def rafters(m, S, every=1.1, w=.13, h=.18, tag="T:tar", keep=None, seed=4):
    rng, n = random.Random(seed), max(2, round(S.w / every))
    for i in range(n + 1):
        u = clamp(i / n, .012, .988)
        lo, hi = 0.0, 1.0
        if keep:
            alive = [k / 12 for k in range(13) if keep(u, k / 12)]
            if not alive or rng.random() < .15:
                continue
            lo, hi = max(0, min(alive) - rng.uniform(0, .15)), min(1, max(alive) + rng.uniform(.0, .22))
            if hi - lo < .15:
                continue
        k = 3 if S.sag else 1
        for j in range(k):
            m.beam(S.at(u, lo + (hi - lo) * j / k, -.10), S.at(u, lo + (hi - lo) * (j + 1) / k, -.10), w, h, tag if rng.random() > .3 or not keep else "T:char", keep=True)


def gutter(m, S, side, tag="M:tin_grey", pipes=(0.02, 0.98), z_foot=0.1, wall=0.5):
    """Half-round gutter along the eave and its down pipes; side = outward direction."""
    o = Vector(side)
    pts = [S.at(i / 8, 0) + o * .10 - UP * (.02 + .03 * (i % 3)) for i in range(9)]
    m.add(tube(pts, .085, 6), tag, keep=True)
    for u in pipes:
        p = S.at(u, 0) + o * .08 - UP * .05
        q = p - o * wall
        m.add(tube([p, q - UP * .55, (q.x, q.y, z_foot + .25), Vector((q.x, q.y, z_foot)) + o * .18], .055, 6), "M:cast" if u < .5 else tag, keep=True)


def pipe(m, S, u, v, h=1.5, r=.13, lit=None):
    """Stove pipe through the roof with a tin flashing and a hat."""
    p = S.at(u, v, .15)
    m.add(S.box(u - .42 / S.w, u + .42 / S.w, v - .45 / S.h, v + .5 / S.h, .17, .20), "M:tin_grey", keep=True)
    m.add(cylinder(p - UP * .2, p + UP * h, r, r * .95, 9), "M:tin_rust" if h > 1.4 else "M:cast", keep=True)
    m.add(cylinder(p + UP * (h + .10), p + UP * (h + .30), r * 2.0, .03, 9), "M:cast", keep=True)
    m.add(tube([p + UP * h * .8, S.at(u + 1.2 / S.w, min(.99, v + .5 / S.h), .16)], .014, 4), "M:bare", keep=True)
    m.smoke.append((p + UP * h, 1.9, .75))
    m.runs.append((S, u, v, .5, "soot"))


def glazing(b, S, area=(0, 1, 0, 1), pane=1.25, rows=2, patched=.2, seed=1, base=0.0, lit=.9):
    """Sloping roof glass: bars, panes, some replaced by tin or welded plate. Glows in state 0, boarded in state 1."""
    m, rng = b.body, random.Random(seed)
    u0, u1, v0, v1 = area
    n = max(1, round(S.w * (u1 - u0) / pane))
    out = S.n0
    for i in range(n + 1):
        u = u0 + (u1 - u0) * i / n
        m.add(S.box(u - .035 / S.w, u + .035 / S.w, v0, v1, base - .06, base + .10), "M:cast", keep=True)
    for j in range(rows + 1):
        v = v0 + (v1 - v0) * j / rows
        m.add(S.box(u0, u1, v - .03 / S.h, v + .03 / S.h, base - .04, base + .07), "M:cast", keep=True)
    for i in range(n):
        for j in range(rows):
            a0, a1, c0, c1 = u0 + (u1 - u0) * i / n, u0 + (u1 - u0) * (i + 1) / n, v0 + (v1 - v0) * j / rows, v0 + (v1 - v0) * (j + 1) / rows

            def q(h):
                return [S.at(a0, c0, base + h), S.at(a1, c0, base + h), S.at(a1, c1, base + h), S.at(a0, c1, base + h)]
            k = rng.random()
            if b.ruin and k < .7:
                continue
            if k < patched:
                m.add(S.box(a0 - .05 / S.w, a1 + .05 / S.w, c0 - .06 / S.h, c1 + .06 / S.h, base + .06, base + .10, rng.uniform(-.03, .03)), rng.choice(["M:tin_rust", "M:plate_primer", "M:tin_grey", "T:boards_old"]), keep=True)
                continue
            m.quad(q(.02), "P:glass_dark", out)
            m.quad(q(-.03), "P:soot", -out)
            if not b.ruin:
                if rng.random() < lit:
                    b.lit.quad(q(.035), "G:glass_lit", out)
                b.dark.quad(q(.085), "G:cover_crack" if rng.random() < .1 else rng.choice(["P:tarpaper", "P:tarpaper", "P:cover_board"]), out)


def cowl(m, S, u, v, s=1.0):
    """Riveted roof ventilator."""
    p = S.at(u, v, .1)
    m.add(revolve([(.62 * s, p.z - .3), (.55 * s, p.z + .25), (.36 * s, p.z + .4), (.36 * s, p.z + 1.05 * s)], 12, (p.x, p.y)), "M:tin_grey", keep=True)
    m.add(revolve([(.30 * s, p.z + 1.1 * s), (.80 * s, p.z + 1.1 * s), (.74 * s, p.z + 1.25 * s), (.10, p.z + 1.62 * s)], 12, (p.x, p.y)), "M:tin_rust", keep=True)
    for k in range(4):
        a = k * math.pi / 2 + .4
        m.beam((p.x + .4 * s * math.cos(a), p.y + .4 * s * math.sin(a), p.z + .9 * s), (p.x + .55 * s * math.cos(a), p.y + .55 * s * math.sin(a), p.z + 1.2 * s), .05, .05, "M:cast", keep=True)
    m.smoke.append((p + UP * s, 1.8, .6))
    m.runs.append((S, u, v, .7, "rust"))


def ladder(m, S, u, v0, v1):
    """Roof ladder hooked over the ridge."""
    for d in (-.22, .22):
        m.add(S.box(u + d / S.w - .035 / S.w, u + d / S.w + .035 / S.w, v0, v1, .19, .26), "T:grey", keep=True)
    n = int((v1 - v0) * S.h / .36)
    for k in range(n):
        v = v0 + (v1 - v0) * (k + .5) / n
        m.add(S.box(u - .26 / S.w, u + .26 / S.w, v - .025 / S.h, v + .025 / S.h, .24, .29), "T:boards_new" if k % 5 else "T:grey", keep=True)


# ------------------------------------------------------------------ walls and openings
class Build:
    """The models of one building: body, what glows in state 0, what covers it in state 1."""

    def __init__(self, name, seed, ruin=False, broken="STONE"):
        self.ruin = ruin
        self.body = Model("SM_VEL_%s_%s" % (name, "Ruin" if ruin else "Body"), seed, broken)
        self.lit, self.dark = Model("SM_VEL_%s_Lit" % name, seed + 1), Model("SM_VEL_%s_Dark" % name, seed + 2)
        self.rng = random.Random(seed * 7)

    def all(self):
        return [self.body] if self.ruin else [self.body, self.lit, self.dark]

    def wall(self, F, poly, th, tag, openings=(), slice_=1.9, surround="STONE"):
        """poly: outline in (s, z). openings: dicts kind, s, z, w, h, arch."""
        part = self.body.add(prism(poly, -th, 0, F), tag, slice_)
        for o in openings:
            c = arch_poly(o["s"], o["w"], o["z"], o["z"] + o["h"] - o["w"] / 2, 8) if o.get("arch") else [(o["s"] + o["w"] / 2, o["z"]), (o["s"] + o["w"] / 2, o["z"] + o["h"]), (o["s"] - o["w"] / 2, o["z"] + o["h"]), (o["s"] - o["w"] / 2, o["z"])]
            self.body.carve(part, [prism(c, -th - .1, .1, F)], tag)
        for o in openings:
            getattr(self, o.get("kind", "window"))(F, o, th, surround)
        return part

    def window(self, F, o, th, surround):
        m, s, z, w, h, r = self.body, o["s"], o["z"], o["w"], o["h"], self.rng
        dead = self.ruin and r.random() < .75
        out = F.to_3x3() @ Vector((0, 1, 0))
        m.add(lbox(F, s - w / 2 - .16, s + w / 2 + .16, -.12, .11, z - .17, z), surround)
        if o.get("arch"):
            zc, rad, n = z + h - w / 2, w / 2, 9
            for k in range(n):                                                  # voussoirs
                a0, a1 = math.pi * k / n + .012, math.pi * (k + 1) / n - .012
                e = .05 if k != n // 2 else .10
                m.add(prism([(s + math.cos(a) * q, zc + math.sin(a) * q) for a, q in ((a0, rad), (a0, rad + .27 + e), (a1, rad + .27 + e), (a1, rad))], -.1, .05 + e * .3, F), surround)
        else:
            m.add(lbox(F, s - w / 2 - .22, s + w / 2 + .22, -.14, .06, z + h, z + h + .26), o.get("lintel", surround))
        d, bar = -.20, o.get("bar", "M:cast")
        if not dead:
            for k in range(1, 3 if w > 1.5 else 2):
                x = s - w / 2 + w * k / (3 if w > 1.5 else 2)
                m.add(lbox(F, x - .03, x + .03, d - .02, d + .06, z, z + h), bar)
            m.add(lbox(F, s - w / 2, s + w / 2, d - .02, d + .07, z + h * .58, z + h * .58 + .06), bar)
        for e in (-1, 1):
            m.add(lbox(F, s + e * (w / 2 - .035) - .035, s + e * (w / 2 - .035) + .035, d - .03, d + .08, z, z + h), bar)
        if dead:
            return
        nx = max(1, round(w / 1.4))
        for k in range(nx):
            a, b = s - w / 2 + w * k / nx, s - w / 2 + w * (k + 1) / nx

            def pane(depth):
                return [F @ Vector(p) for p in ((a, depth, z), (b, depth, z), (b, depth, z + h), (a, depth, z + h))]
            m.quad(pane(d), "P:glass_dark", out)
            m.quad(pane(d - .03), "P:soot", -out)
            if not self.ruin:
                if self.rng.random() < o.get("lit", .85) or w >= 2:
                    self.lit.quad(pane(d + .012), "G:glass_lit", out)
                self.dark.quad(pane(d + .10), "G:cover_crack" if r.random() < .22 else "P:cover_board", out)

    def door(self, F, o, th, surround):
        """Sliding door of two leaves on a rail. Lit: one leaf open; dark: shut."""
        m, s, z, w, h, r = self.body, o["s"], o["z"], o["w"], o["h"], self.rng
        m.add(lbox(F, s - w / 2 - .35, s + w / 2 + .35, -.2, .10, z + h, z + h + .42), o.get("lintel", "T:tar"))
        for e in (-1, 1):
            m.add(lbox(F, s + e * (w / 2 + .14) - .14, s + e * (w / 2 + .14) + .14, -.1, .07, z, z + h), surround)
            m.add(lbox(F, s + e * (w / 2 + .1) - .16, s + e * (w / 2 + .1) + .16, .05, .30, z, z + .55), "STONE")
        rail = o.get("rail", 1.0)
        m.add(lbox(F, s - w * rail, s + w * rail, .12, .20, z + h + .10, z + h + .24), "M:bare")
        leaf, tag = w / 2, o.get("tag", "T:green")

        def one(mm, x, depth):
            n = max(3, round(leaf / .55))
            for k in range(n):
                a = x + leaf * k / n
                mm.add(lbox(F, a + .01, a + leaf / n - .01, depth, depth + .06, z + .06 + r.uniform(0, .04), z + h + .02), tag if r.random() > .16 else "T:boards_old")
            for zz in (.12, .5, .86):
                mm.add(lbox(F, x, x + leaf, depth + .06, depth + .11, z + h * zz, z + h * zz + .16), "T:tar" if zz != .5 else "M:cast")
            p, q = F @ Vector((x + .1, depth + .085, z + h * .16)), F @ Vector((x + leaf - .1, depth + .085, z + h * .86))
            mm.beam(p, q, .05, .16, "T:tar")
            for e in (.2, .8):
                mm.add(lbox(F, x + leaf * e - .05, x + leaf * e + .05, depth + .05, depth + .12, z + h - .1, z + h + .26), "M:cast")
        if self.ruin:
            if r.random() < .6:
                one(m, s - w / 2 - leaf * .8, .10)
            return
        one(m, s - w / 2 - leaf * o.get("open_left", .0), .10)
        one(self.lit, s + leaf * o.get("open", .8), .10)
        one(self.dark, s, .10)

    def bricked(self, F, o, th, _surround):
        self.body.add(lbox(F, o["s"] - o["w"] / 2, o["s"] + o["w"] / 2, -th, -.10, o["z"], o["z"] + o["h"]), o.get("tag", "BRICK"), 1.5)

    def hole(self, F, o, th, _surround):
        return

    def lamp(self, F, s, z, arm=.7):
        """Yard lamp on a bent arm: tin shade, glowing face only when lit."""
        m = self.body
        p = [F @ Vector(q) for q in ((s, .02, z), (s, arm * .5, z + .28), (s, arm, z + .22), (s, arm, z + .02))]
        m.add(tube(p, .03, 5), "M:cast", keep=True)
        c = p[-1]
        m.add(revolve([(.05, c.z - .19), (.29, c.z - .20), (.27, c.z - .16), (.10, c.z + .02), (.05, c.z + .12)], 10, (c.x, c.y)), "M:plate_paint", keep=True)
        self.lit.quad([(c.x + a, c.y + b, c.z - .215) for a, b in ((-.2, -.2), (.2, -.2), (.2, .2), (-.2, .2))], "G:lamp", (0, 0, -1))
        self.lit.add(revolve([(.02, c.z - .30), (.09, c.z - .27), (.10, c.z - .20), (.02, c.z - .19)], 8, (c.x, c.y)), "G:lamp", keep=True)
        return c


def stack(m, x, y, z0, z1, a, b, tag="STONE", cap="STONE", pots=2, lean=0.0):
    """Chimney stack with a stepped cap."""
    m.add(cbox((x, y, (z0 + z1) / 2), (a, b, z1 - z0), 0, lean, lean * .7), tag, 1.6, keep=True)
    for k, e in ((0, .10), (1, .2), (2, .08)):
        m.add(cbox((x, y, z1 + .08 + .17 * k), (a + e * 2, b + e * 2, .16)), cap, keep=True)
    for i in range(pots):
        q = y + (i - (pots - 1) / 2) * b / max(1, pots) * .9
        m.add(revolve([(.17, z1 + .5), (.15, z1 + .9), (.19, z1 + .95), (.10, z1 + .96)], 8, (x, q)), "PANTILE", keep=True)
    m.smoke.append((Vector((x, y, z1 + .3)), 2.6, .8))


# ------------------------------------------------------------------ UV, paint, joining
def part_uv(p, rng):
    bm = p.bm
    lay = bm.loops.layers.uv.new("UVMap")
    bm.normal_update()
    if p.fit == "area":                                                      # one cloth picture over the whole part
        us = [Vector((v.co.x, v.co.y)) for v in bm.verts]
        x0, y0, x1, y1 = min(u.x for u in us), min(u.y for u in us), max(u.x for u in us), max(u.y for u in us)
    for f in bm.faces:
        tag, n = C.TAGS[f.material_index], f.normal
        if n.length < .5:
            continue
        flat = abs(n.z) > .97
        if tag in TILES:
            size = TILES[tag][1]
            if tag in ("SLATE", "PANTILE", "FELT") and not flat:
                a = UP.cross(n).normalized()
                b = n.cross(a)
            else:
                i = max(range(3), key=lambda q: abs(n[q]))
                a, b = [(Vector((0, 1, 0)), UP), (Vector((1, 0, 0)), UP), (Vector((0, 1, 0)), Vector((1, 0, 0)))][i]
            for lp in f.loops:
                lp[lay].uv = (lp.vert.co.dot(a) / size, lp.vert.co.dot(b) / size)
            continue
        if tag[0] in LANES:
            r0, r1 = LANES[tag[0]][1][tag[2:]]
            tin = "tin" in tag
            if tin:
                a = Vector((1, 0, 0)) if flat else UP.cross(n).normalized()
            else:
                e = max(f.edges, key=lambda q: q.calc_length())
                a = (e.verts[1].co - e.verts[0].co).normalized()
            b = n.cross(a)
            us, vs = [lp.vert.co.dot(a) for lp in f.loops], [lp.vert.co.dot(b) for lp in f.loops]
            u0, v0, dv = min(us), min(vs), max(vs) - min(vs)
            lane = LANE_M * (r1 - r0) * .94
            k = max(1.0, dv / lane)
            ou = rng.randrange(32) / 32 if tin else rng.random()
            flip = tin and p.keep and rng.random() < .5
            free = 0.0 if tin else max(0.0, 1 - dv / (lane * k)) * rng.random()
            for lp, u, v in zip(f.loops, us, vs):
                q = (clamp((v - v0) / max(2.0, dv)) if flip else 1 - clamp((v - v0) / max(2.0, dv))) if tin else clamp((v - v0) / (lane * k) + free)      # tin: a sheet of 2 m fills the lane, waves stay 10 cm
                lp[lay].uv = (ou + (u - u0) / (LANE_M * (1.0 if tin else k)), 1 - (r0 + (r1 - r0) * (.03 + .94 * q)))
            continue
        i = CELLS.index(tag[2:])
        cu, cv = (i % 4) / 4, 1 - (i // 4 + 1) / 4
        if p.fit == "area":
            for lp in f.loops:
                s, t = (lp.vert.co.y - y0) / max(y1 - y0, .01), (lp.vert.co.x - x0) / max(x1 - x0, .01)
                lp[lay].uv = (cu + .25 * (.02 + .96 * s), cv + .25 * (.02 + .96 * t))
            continue
        a = Vector((0, 1, 0)) if flat else n.cross(UP).normalized()           # the frame is left-handed (mirrored in finish): this way letters read right
        b = a.cross(n)
        us, vs = [lp.vert.co.dot(a) for lp in f.loops], [lp.vert.co.dot(b) for lp in f.loops]
        if "glass" in tag and rng.random() < .5:                                # neighbours do not show the same panes
            us = [-u for u in us]
        du, dv = max(max(us) - min(us), .01), max(max(vs) - min(vs), .01)
        su, sv = (1, 1) if p.fit else (min(1, du / 1.6), min(1, dv / 1.6))
        ou, ov = (0, 0) if p.fit else (rng.uniform(0, 1 - su), rng.uniform(0, 1 - sv))
        for lp, u, v in zip(f.loops, us, vs):
            lp[lay].uv = (cu + .25 * (.012 + .976 * (ou + su * (u - min(us)) / du)), cv + .25 * (.012 + .976 * (ov + sv * (v - min(vs)) / dv)))


def paint(m, p, n, tag, ao):
    soot, dust = .62 * ao, 0.0
    for c, r, s in m.smoke:
        d = p - c
        q = math.sqrt(d.x ** 2 + d.y ** 2 + (d.z * (.55 if d.z < 0 else 1)) ** 2) / r
        soot = max(soot, s * (1 - smooth(.25, 1.0, q)) * (.6 + .6 * nz(p, 1.3, 2)))
    for c, r, s in m.wounds:
        q = (p - c).length / r
        soot, dust = max(soot, s * (1 - smooth(.6, 1.7, q)) * (.5 + .7 * nz(p, .9, 5))), max(dust, .6 * (1 - smooth(.4, 1.5, q)))
    big, small = nz(p, .16, 11), nz(p, .7, 23)
    up = clamp(n.z)
    moss = 0.0
    if tag in ("SLATE", "PANTILE", "FELT"):
        moss = smooth(.47, .66, .62 * big + .38 * small + .25 * ao) * m.moss * 1.45
        for S, u0, v0, w, kind in m.runs:                                       # what the rain washed down from a repair, a pipe or a dormer
            q = p - S.at(u0, v0)
            al, down = abs(q.dot((S.b - S.a).normalized())), -q.dot((S.c - S.a).normalized())
            if q.length < 9 and abs(q.dot(S.n0)) < .8 and down > -.6:
                k = (1 - smooth(w * .7, w + .8, al)) * (1 - smooth(.5, 6.5, down)) * (.45 + .9 * nz((p.x * .2, p.y, 0), 1.7, 3))
                if kind == "rust":
                    dust = max(dust, .9 * k)
                else:
                    soot = max(soot, .85 * k)
    elif tag in ("STONE", "BRICK", "INFILL", "T:grey", "T:tar", "T:boards_old"):
        damp = 1 - smooth(.1, 2.2, p.z)
        moss = m.moss * (smooth(.5, .8, damp * .6 + .5 * small) + .5 * smooth(.6, .8, big) * (1 if n.x > .3 else .35) + .5 * up * smooth(.5, .7, small))
    elif tag == "BALLAST":                                                    # weeds and washed-in earth between the tracks
        moss = m.moss * smooth(.46, .68, .55 * big + .45 * small) * up
    if p.z < 1.3 and tag not in ("FLOOR", "MUD", "BALLAST", "SETTS"):
        dust = max(dust, (1 - smooth(.15, 1.2, p.z + .5 * (small - .5))) * .75)
    dust = max(dust, m.dust * up * smooth(.45, .75, small), .5 * m.dust * smooth(.55, .8, big))
    soot = max(soot, .72 * smooth(.45, .72, nz(p, .13, 41)))
    if tag.startswith("M:tin"):                                               # sheets have lain under chimneys for years
        soot, dust = max(soot, .22 + .42 * nz(p, .55, 61)), max(dust, .55 * smooth(.35, .75, nz(p, .8, 67)) * (.4 + .6 * up))
    if tag == "SCRAP" and getattr(m, "coal", False):
        soot, dust = .80 + .15 * small, 0.0
    if tag[0] == "G":                                                         # R dims the glow: rooms are not lit evenly
        return (.75 * smooth(.40, .68, nz(p, .42, 77)) if "glass" in tag else .62 if "crack" in tag else 0.0), 0.0, 0.0
    return clamp(soot, 0, .95), clamp(moss, 0, .9), clamp(dust, 0, .85)


def finish(m, smooth_deg=36.0):
    """Joins, paints, mirrors Y. Returns (object, hulls, info)."""
    if m.cuts:
        C.apply_damage(m)
    rng, bm = random.Random(7), bmesh.new()
    for p in m.parts:
        if not p.bm.faces:
            continue
        part_uv(p, rng)
        if p.slice > 0:
            C.slice_part(p.bm, p.slice)
        for f in p.bm.faces:
            f.smooth = True
        me = bpy.data.meshes.new("tmp")
        p.bm.to_mesh(me)
        p.bm.free()
        bm.from_mesh(me)
        bpy.data.meshes.remove(me)
    bmesh.ops.triangulate(bm, faces=bm.faces, quad_method="BEAUTY", ngon_method="BEAUTY")
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.calc_area() < 1e-6], context="FACES")
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    bm.normal_update()
    col = bm.loops.layers.float_color.new("Col")
    ao = C.occlusion(bm, BVHTree.FromBMesh(bm), rays=14, reach=2.6)
    for f in bm.faces:
        tag = C.TAGS[f.material_index]
        for lp in f.loops:
            lp[col] = (*paint(m, lp.vert.co, f.normal, tag, 0 if tag[0] == "G" else ao(lp.vert.co, f.normal)), 1.0)
    slots = [s for s in SLOT_ORDER if any(slot_of(C.TAGS[f.material_index]) == s for f in bm.faces)]
    index = [slots.index(slot_of(t)) if slot_of(t) in slots else 0 for t in C.TAGS]
    for f in bm.faces:
        f.material_index = index[f.material_index]
    lo, hi = C._bbox(bm)
    per = {s[6:]: sum(1 for f in bm.faces if f.material_index == i) for i, s in enumerate(slots)}
    bm.transform(Matrix.Diagonal((1, -1, 1, 1)))
    bmesh.ops.reverse_faces(bm, faces=bm.faces)
    me = bpy.data.meshes.new(m.name)
    bm.to_mesh(me)
    bm.free()
    for s in slots:
        me.materials.append(material(s))
    me.set_sharp_from_angle(angle=math.radians(smooth_deg))
    ob = bpy.data.objects.new(m.name, me)
    bpy.context.scene.collection.objects.link(ob)
    me.color_attributes.active_color = me.color_attributes["Col"]
    me.color_attributes.render_color_index = me.color_attributes.find("Col")
    hulls = [hull_object(m.name, i, pts) for i, pts in enumerate(m.hulls)]
    info = dict(tris=len(me.polygons), slots=slots, tris_per_slot=per, hulls=len(hulls), nav_boxes=m.nav, bounds_m=[[round(v, 3) for v in lo], [round(v, 3) for v in hi]])
    info.update(getattr(m, "extra", {}))
    print("BUILT %s: %d tris %s, %d hulls, bounds %s" % (m.name, info["tris"], per, len(hulls), info["bounds_m"]), flush=True)
    return ob, hulls, info


def hull_object(name, i, pts):
    hb = bmesh.new()
    vs = [hb.verts.new((p.x, -p.y, p.z)) for p in pts]
    res = bmesh.ops.convex_hull(hb, input=vs, use_existing_faces=False)
    kill = [g for g in set(res["geom_interior"]) | set(res["geom_unused"]) if isinstance(g, bmesh.types.BMVert)]
    if kill:
        bmesh.ops.delete(hb, geom=kill, context="VERTS")
    bmesh.ops.triangulate(hb, faces=hb.faces)
    bmesh.ops.recalc_face_normals(hb, faces=hb.faces)
    hm = bpy.data.meshes.new("UCX_%s_%02d" % (name, i))
    hb.to_mesh(hm)
    hb.free()
    ho = bpy.data.objects.new(hm.name, hm)
    ho.hide_render = ho.hide_viewport = True
    bpy.context.scene.collection.objects.link(ho)
    return ho


# ------------------------------------------------------------------ preview material: the same sums as M_VEL_Works
def material(name):
    mat = bpy.data.materials.get(name)
    if mat:
        return mat
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    glow = name.endswith("Glow")
    key = "Atlas" if glow else name[6:]

    def node(kind, **kw):
        n = nt.nodes.new(kind)
        for k, v in kw.items():
            setattr(n, k, v)
        return n

    def tex(kind, colour):
        n = node("ShaderNodeTexImage")
        n.image = bpy.data.images.load(TEX % (key, kind), check_existing=True)
        n.image.colorspace_settings.name = "sRGB" if colour else "Non-Color"
        return n.outputs[0]

    def math_(op, a, b):
        n = node("ShaderNodeMath", operation=op)
        for i, v in enumerate((a, b)):
            if isinstance(v, (int, float)):
                n.inputs[i].default_value = v
            else:
                nt.links.new(v, n.inputs[i])
        return n.outputs[0]

    def mixc(f, a, b, mode="MIX"):
        n = node("ShaderNodeMix", data_type="RGBA", blend_type=mode)
        for i, v in ((0, f), (6, a), (7, b)):
            if isinstance(v, tuple):
                n.inputs[i].default_value = (*v, 1)
            elif isinstance(v, float):
                n.inputs[i].default_value = v
            else:
                nt.links.new(v, n.inputs[i])
        return n.outputs[2]
    sep, vc = node("ShaderNodeSeparateColor"), node("ShaderNodeVertexColor", layer_name="Col")
    nt.links.new(vc.outputs[0], sep.inputs[0])
    soot, moss, dust = sep.outputs[0], sep.outputs[1], sep.outputs[2]
    orm = node("ShaderNodeSeparateColor")
    nt.links.new(tex("ORM", False), orm.inputs[0])
    c = tex("BC", True)
    lum = node("ShaderNodeRGBToBW")
    nt.links.new(c, lum.inputs[0])
    # the picture's own relief breaks the edge of every layer
    edge = math_("ADD", math_("SUBTRACT", 1.0, orm.outputs[0]), 0.55)
    kd = math_("MINIMUM", math_("MULTIPLY", dust, edge), 1.0)
    km = math_("MINIMUM", math_("MULTIPLY", moss, math_("MULTIPLY", edge, 1.35)), 1.0)
    c = mixc(math_("MULTIPLY", kd, 0.75), c, (.185, .125, .075))
    mossc = mixc(math_("MULTIPLY", lum.outputs[0], 2.0), (.020, .026, .010), (.085, .088, .034))
    c = mixc(km, c, mossc)
    c = mixc(math_("MULTIPLY", soot, 0.85), c, mixc(1.0, c, (.16, .145, .135), "MULTIPLY"))
    bsdf, out = node("ShaderNodeBsdfPrincipled"), node("ShaderNodeOutputMaterial")
    nt.links.new(c, bsdf.inputs["Base Color"])
    cover = math_("SUBTRACT", 1.0, math_("MINIMUM", math_("ADD", kd, math_("ADD", km, math_("MULTIPLY", soot, .5))), 1.0))
    nt.links.new(math_("MULTIPLY", orm.outputs[2], cover), bsdf.inputs["Metallic"])
    nt.links.new(math_("ADD", math_("MULTIPLY", orm.outputs[1], cover), math_("MULTIPLY", math_("SUBTRACT", 1.0, cover), .88)), bsdf.inputs["Roughness"])
    inv, ng = node("ShaderNodeInvert"), node("ShaderNodeSeparateColor")
    com = node("ShaderNodeCombineColor")
    nt.links.new(tex("N", False), ng.inputs[0])
    nt.links.new(ng.outputs[1], inv.inputs[1])
    nt.links.new(ng.outputs[0], com.inputs[0])
    nt.links.new(inv.outputs[0], com.inputs[1])
    nt.links.new(ng.outputs[2], com.inputs[2])
    nm = node("ShaderNodeNormalMap")
    nt.links.new(com.outputs[0], nm.inputs[1])
    nt.links.new(nm.outputs[0], bsdf.inputs["Normal"])
    if glow:
        nt.links.new(c, bsdf.inputs["Emission Color"])
        nt.links.new(math_("MULTIPLY", math_("MULTIPLY", tex("E", False), 3.0), math_("SUBTRACT", 1.0, soot)), bsdf.inputs["Emission Strength"])
    nt.links.new(bsdf.outputs[0], out.inputs[0])
    return mat


# ------------------------------------------------------------------ export and pictures
def export(built, kit):
    """FBX in cm per mesh and one line per mesh in fbx/<kit>.json."""
    done = {}
    us = bpy.context.scene.unit_settings
    us.system, us.scale_length, us.length_unit = "METRIC", 0.01, "CENTIMETERS"
    for ob, hulls, info in built:
        C.lightmap(ob)
        ob.data.uv_layers.active = ob.data.uv_layers["UVMap"]
        for o in [ob] + hulls:
            o.hide_viewport = False
            o.data.transform(Matrix.Scale(100.0, 4))
        bpy.ops.object.select_all(action="DESELECT")
        for o in [ob] + hulls:
            o.select_set(True)
        bpy.context.view_layer.objects.active = ob
        bpy.ops.export_scene.fbx(filepath=OUT + "fbx/%s.fbx" % ob.name, use_selection=True, object_types={"MESH"}, global_scale=1.0, apply_unit_scale=True,
                                 apply_scale_options="FBX_SCALE_NONE", axis_forward="X", axis_up="Z", mesh_smooth_type="FACE", use_tspace=True, bake_anim=False,
                                 add_leaf_bones=False, use_custom_props=False, colors_type="LINEAR", prioritize_active_color=True)
        done[ob.name] = info
    json.dump(done, open(OUT + "fbx/%s.json" % kit, "w"), indent=1)


def stage(ground="Ballast", size=70):
    """Ground under the preview."""
    me = bpy.data.meshes.new("ground")
    bm = bmesh.new()
    n = 24
    vs = [[bm.verts.new(((i / n - .5) * size * 2, (j / n - .5) * size * 2, 0)) for j in range(n + 1)] for i in range(n + 1)]
    lay, col = bm.loops.layers.uv.new("UVMap"), bm.loops.layers.float_color.new("Col")
    for i in range(n):
        for j in range(n):
            f = bm.faces.new([vs[i][j], vs[i + 1][j], vs[i + 1][j + 1], vs[i][j + 1]])
            for lp in f.loops:
                p = lp.vert.co
                lp[lay].uv = (p.x / 4, p.y / 4)
                lp[col] = (.35 * nz(p, .1, 3), .5 * smooth(.5, .7, nz(p, .08, 9)), .8 * smooth(.3, .6, nz(p, .06, 1)), 1)
    bm.to_mesh(me)
    ob = bpy.data.objects.new("ground", me)
    me.materials.append(material("M_VEL_" + ground))
    bpy.context.scene.collection.objects.link(ob)


def shoot(path, target, arm=30.0, pitch=57.0, yaw=0.0, night=True, size=(1280, 720), fov=90.0, samples=24, lamps=()):
    """target in the authoring frame (+Y east). lamps: (x, y, z, kind, power, reach)."""
    import light_rig
    s = bpy.context.scene
    (light_rig.night if night else light_rig.daylight)()
    for x, y, z, kind, power, reach in lamps:
        light_rig.lamp((x, -y, z), kind, power, reach)
    light_rig.camera((target[0], -target[1], target[2] if len(target) > 2 else 0), arm, pitch, -yaw, fov)
    s.render.engine = "BLENDER_EEVEE" if bpy.app.version >= (5, 0, 0) else "BLENDER_EEVEE_NEXT"
    s.eevee.taa_render_samples = samples
    s.render.resolution_x, s.render.resolution_y = size
    s.render.image_settings.file_format = "JPEG"
    s.render.image_settings.quality = 90
    s.render.filepath = path
    bpy.ops.render.render(write_still=True)
