"""Old paving as real stones: the setts of the square under player 2 (SquareSetts), the basin's rim (BasinRim) and the cast slabs of the Soviet stands (YardSlabs).
Blender 5 headless; reads strips/slabs of <gen>/Coop_Paris_dress.json, so the meshes belong to that ground.  -> Saved/Paris/terrain/yards/FBX and yards.json (pivots)
    Blender5.0.exe -b --factory-startup --python gen_yards.py -- D:/.../gen_r6"""
import json
import math
import os
import random
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisArcInvalides")
import bmesh  # noqa: E402
import bpy  # noqa: E402
import pai_common as C  # noqa: E402

OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/yards"
os.makedirs(OUT, exist_ok=True)
data = json.load(open(sys.argv[-1] + "/Coop_Paris_dress.json"))
C.reset()
r = random.Random(1836)


class Sheet:
    """Loose polygons in centimetres round a pivot; UVs lie in the plain band at the top of the quay stone texture."""

    def __init__(self, name, pivot):
        self.name, self.pivot, self.bm = name, pivot, bmesh.new()
        self.uv, self.col = self.bm.loops.layers.uv.new("UVMap"), self.bm.loops.layers.float_color.new("Col")

    def stone(self, pts, tone, inner=None, stains=(), uv_scale=1.0 / 900.0, skirt=9.0, edge=(0.0, 0.0)):
        """pts: outline (x, y, z) counter-clockwise from above; tone: (soot, dust); inner: share of a second ring that carries the clean tone; edge: extra (soot, dust) on the outline."""
        px, py, pz = self.pivot
        u0, v0 = r.random(), r.uniform(0.915, 0.93)
        cx, cy, cz = (sum(p[i] for p in pts) / len(pts) for i in range(3))
        a = r.choice((0.0, math.pi))
        ca, sa = math.cos(a), math.sin(a)

        reach = max(max(abs(p[1] - cy) for p in pts) * uv_scale, 1e-6)
        squeeze = min(0.55, 0.036 / reach)                                                  # the whole stone fits into the band: clamping smeared big slabs into stripes at two edges

        def uv(p):
            x, y = (p[0] - cx) * uv_scale, (p[1] - cy) * uv_scale
            if skirt and p[2] < cz - 0.7 * skirt:                                              # the foot of a side face: down the wall means along the texture, not one stretched line
                x, y = x + 0.4 * skirt * uv_scale, y * 0.9
            v = (x * sa + y * ca) * squeeze
            return u0 + x * ca - y * sa, (min(0.99, max(0.91, v0 + 0.02 + v)) if squeeze == 0.55 else 0.952 + v)

        def face(ps, tones):
            f = self.bm.faces.new([self.bm.verts.new((p[0] - px, -(p[1] - py), p[2] - pz)) for p in reversed(ps)])
            for loop, p, t in zip(f.loops, reversed(ps), reversed(tones)):
                loop[self.uv].uv = uv(p)
                loop[self.col] = (min(1.0, max(0.0, t[0])), 0.0, min(1.0, max(0.0, t[1])), 1.0)
        n, rim = len(pts), (tone[0] + edge[0], tone[1] + edge[1])
        if inner is None:
            face(pts, [(rim[0] + r.uniform(-0.08, 0.08), rim[1]) for _ in pts])
        else:
            ring = [(cx + (p[0] - cx) * inner, cy + (p[1] - cy) * inner, cz + (p[2] - cz) * inner) for p in pts]
            wet = [max([math.exp(-((p[0] - q[0]) ** 2 + (p[1] - q[1]) ** 2) / q[2] ** 2) for q in stains] or [0.0]) for p in ring]
            stain = [(tone[0] + r.uniform(-0.14, 0.14) + 0.6 * w, (tone[1] + r.uniform(-0.2, 0.2)) * (1.0 - w)) for w in wet]
            for k in range(n):
                j = (k + 1) % n
                face([pts[k], pts[j], ring[j], ring[k]], [rim, rim, stain[j], stain[k]])
            face(ring, stain)
        for k in range(n if skirt else 0):
            a, b = pts[k], pts[(k + 1) % n]
            face([(a[0], a[1], a[2] - skirt), (b[0], b[1], b[2] - skirt), b, a], [(0.9, 0.3)] * 2 + [rim] * 2)

    def done(self):
        bmesh.ops.triangulate(self.bm, faces=self.bm.faces)
        self.bm.normal_update()
        me = bpy.data.meshes.new(self.name)
        self.bm.to_mesh(me)
        up = sum(1 for p in me.polygons if p.normal.z > 0.5)
        me.materials.append(bpy.data.materials.new("M_Paris_Stone"))
        me.color_attributes.active_color = me.color_attributes["Col"]
        me.color_attributes.render_color_index = me.color_attributes.find("Col")
        me.transform(C.Matrix.Scale(0.01, 4))                                                # the exporter of the package wants metres
        ob = bpy.data.objects.new(self.name, me)
        bpy.context.scene.collection.objects.link(ob)
        print("SHEET %s: %d tris, %d of them look up" % (self.name, len(me.polygons), up))
        return ob, [], dict(tris=len(me.polygons), pivot=[round(v, 1) for v in self.pivot])


def middle(rows):
    return [sum(q[i] for q in rows) / len(rows) for i in range(3)]


built = []
for group, name in (("Square", "SM_Paris_SquareSetts"), ("Basin", "SM_Paris_BasinRim")):
    rows = [s for s in data["strips"] if s[0] == group]
    sheet = Sheet(name, middle([s[1:4] for s in rows]))
    for _, x, y, z, yaw, length, width, soot, dust, lift in rows:
        c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        tip, lean = r.uniform(-0.03, 0.03), r.uniform(-0.03, 0.03)
        pts = []
        for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
            for cut in ((0.0, 1.0), (1.0, 0.0)) if i * j > 0 else ((1.0, 0.0), (0.0, 1.0)):       # worn corners
                a, b = i * (length / 2.0 - cut[0] * r.uniform(4, 9)), j * (width / 2.0 - cut[1] * r.uniform(3, 7))
                pts.append((x + c * a - s * b, y + s * a + c * b, z + lift + tip * a + lean * b))
        sheet.stone(pts, (soot, dust), skirt=9.0 if group == "Basin" else 0.0)
    built.append(sheet.done())


sheet = Sheet("SM_Paris_ExitKerbs", (2863.3, -832.4, 145.3))                 # kerbs of the roads that leave the map, half sunk
for x, y, z, yaw in data["exit_kerbs"]:
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    half, wide, top, tip = r.uniform(62, 98), r.uniform(11, 15), r.uniform(1.0, 7.0), r.uniform(-0.03, 0.03)
    sheet.stone([(x + c * a - s * b, y + s * a + c * b, z + top + tip * a) for a, b in ((-half, -wide), (half + r.uniform(-9, 0), -wide), (half, wide), (-half + r.uniform(0, 9), wide))],
                (r.uniform(0.70, 0.95), r.uniform(0.3, 0.8)), skirt=18.0)
built.append(sheet.done())


def split(poly, gap):
    """Cuts an outline along a rough line through its middle; returns the two parts, `gap` apart."""
    cx, cy = sum(p[0] for p in poly) / len(poly) + r.uniform(-40, 40), sum(p[1] for p in poly) / len(poly) + r.uniform(-40, 40)
    a = r.uniform(0, math.pi)
    nx, ny = math.cos(a), math.sin(a)
    out = []
    for sign in (1.0, -1.0):
        part = []
        for k, p in enumerate(poly):
            q = poly[(k + 1) % len(poly)]
            dp, dq = (sign * ((v[0] - cx) * nx + (v[1] - cy) * ny) - gap / 2.0 for v in (p, q))
            if dp >= 0.0:
                part.append(p)
            if dp * dq < 0.0:
                t = dp / (dp - dq)
                part.append((p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t))
        out.append(part)
    return [p for p in out if len(p) > 2]


oil = [(d["x"], d["y"], 0.42 * d["size"]) for d in data["decals"] if d["kind"] == "spill" and d["mat"].endswith("09_AshSoot")]
sheet = Sheet("SM_Paris_YardSlabs", (8951.9, -29598.0, 0.6))                                    # fixed: the saved map holds this place, a moved pivot would shift the slabs until the next save
for x, y, z, wear in data["slabs"]:
    poly, turn = [], math.radians(r.gauss(0, 0.8))
    for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
        big = r.uniform(35, 95) if r.random() < 0.05 + 0.30 * wear else r.uniform(5, 14)          # a knocked corner
        one, two = (i * (148 - big), j * (148 - r.uniform(0, 5))), (i * (148 - r.uniform(0, 5)), j * (148 - big * r.uniform(0.6, 1.3)))
        poly += [two, one] if i * j > 0 else [one, two]
        if big > 30:
            poly.insert(-1, ((one[0] + two[0]) / 2 - i * r.uniform(-8, 14), (one[1] + two[1]) / 2 - j * r.uniform(-8, 14)))
    poly = [(p[0] * math.cos(turn) - p[1] * math.sin(turn), p[0] * math.sin(turn) + p[1] * math.cos(turn)) for p in poly]
    parts = [poly]
    if r.random() < 0.12 + 0.45 * wear:
        parts = split(poly, r.uniform(3, 7))
        if r.random() < 0.35 * wear:
            parts = split(parts[0], r.uniform(3, 8)) + parts[1:]
    base = (r.uniform(0.66, 0.86), r.uniform(0.25, 0.6))
    for part in parts:
        if len(parts) > 1 and r.random() < 0.22 * wear:                                          # this piece is gone or under the dirt
            continue
        tx, ty, lift = r.gauss(0, 0.003 + 0.010 * wear), r.gauss(0, 0.003 + 0.010 * wear), r.uniform(2.0, 4.0) - 2.5 * wear
        sheet.stone([(x + p[0], y + p[1], z + lift + tx * p[0] + ty * p[1]) for p in part], base, inner=0.80, stains=oil, uv_scale=1.0 / 1500.0, skirt=16.0, edge=(0.16, 0.35))
built.append(sheet.done())
C.export(built, OUT, "yards_kit.json")
json.dump({ob.name: info["pivot"] for ob, _, info in built}, open(OUT + "/yards.json", "w"))
print("YARDS_DONE")
