"""Blender (-b --factory-startup): SK_Spreeinsel round-7 rail meshes, built like the convoy map's (bku_rail_meshes.py)
from the parts of SM_RTS_Railway_Track_01 (its FBX export), keeping its UVs and two material slots:

  SM_SPI_DepotThroat_<s|n>  the tram depot ladder off the S-Bahn: switch T1 on the main line (lead), T2 / T3 on the
                            lead's diagonal (branches 1 / 2), all bent along the centrelines from SPI_layout.json
                            (depot_throat); long switch timbers where tracks part, diverging ballast / rails sunk 4 cm /
                            4 mm where they overlap the parent, a point lever at each switch. Origin = (T1 x, T1 y, 0).
  SM_SPI_Crossing_<id>      a plank level-crossing deck per lane over a rail (SPI_layout.json crossings), flush 1 cm under
                            the rail head. Origin = the crossing point, z = the rail panel pivot (ground - 35 + lift).

    blender -b --factory-startup -P spi_rail_meshes.py -- <track.fbx> <SPI_layout.json> <out dir>

The St Andrew's cross is the convoy map's SM_BKU_Andreaskreuz (already in the project)."""
import bpy, bmesh, json, math, sys
a = sys.argv[sys.argv.index("--") + 1:]
TRACK, LAYOUT, OUT = a[0], a[1], a[2]

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=TRACK)
for o in [o for o in bpy.context.scene.objects if o.name.startswith("UCX_")]:
    bpy.data.objects.remove(o)
src = [o for o in bpy.context.scene.objects if o.type == "MESH"][0]
MATS = [s.material for s in src.material_slots]

# ---------------------------------------------------------------------------------------------- parts (UE local cm)
bm = bmesh.new(); bm.from_mesh(src.data)
uvl = bm.loops.layers.uv.active
seen, PARTS = set(), []
for f in bm.faces:
    if f.index in seen:
        continue
    stack, comp = [f], []
    seen.add(f.index)
    while stack:
        g = stack.pop(); comp.append(g)
        for e in g.edges:
            for h in e.link_faces:
                if h.index not in seen:
                    seen.add(h.index); stack.append(h)
    vidx = {}
    verts, faces = [], []
    for g in comp:
        fl = []
        for l in g.loops:
            v = l.vert
            if v.index not in vidx:
                vidx[v.index] = len(verts)
                verts.append((v.co.x, -v.co.y, v.co.z))         # -> UE local
            fl.append((vidx[v.index], (l[uvl].uv.x, l[uvl].uv.y)))
        faces.append((g.material_index, fl))
    xs = [v[0] for v in verts]; ys = [v[1] for v in verts]; zs = [v[2] for v in verts]
    dx, dy = max(xs) - min(xs), max(ys) - min(ys)
    mat = comp[0].material_index
    kind = "ballast" if mat == 1 else "rail" if dx > 900 else "sleeper" if dy > 300 else "small"
    PARTS.append({"kind": kind, "verts": verts, "faces": faces, "cx": (max(xs) + min(xs)) / 2, "cy": (max(ys) + min(ys)) / 2,
                  "min": (min(xs), min(ys), min(zs)), "max": (max(xs), max(ys), max(zs))})
RAIL_C = sum(p["cy"] for p in PARTS if p["kind"] == "rail") / 2.0      # rails' centre in UE local y
SLEEPER = min((p for p in PARTS if p["kind"] == "sleeper"), key=lambda p: p["cx"])
PLATE = max((p for p in PARTS if p["kind"] == "small"), key=lambda p: p["max"][2] - p["min"][2])
RAIL = [p for p in PARTS if p["kind"] == "rail"][0]
print("parts", {k: sum(1 for p in PARTS if p["kind"] == k) for k in ("ballast", "rail", "sleeper", "small")}, "rail centre", RAIL_C)


class Out:
    def __init__(self):
        self.v, self.f = [], []

    def add(self, part, fn, keep=None):
        """fn(x, y, z) (UE local of the part) -> UE world (x, y, z); keep(face centre local) -> bool"""
        base = len(self.v)
        self.v += [fn(*p) for p in part["verts"]]
        for mat, fl in part["faces"]:
            self.f.append((mat, [(base + i, uv) for i, uv in fl]))

    def obj(self, name, mats, origin=(0.0, 0.0, 0.0)):
        me = bpy.data.meshes.new(name)
        bm2 = bmesh.new()
        vs = [bm2.verts.new(((x - origin[0]), -(y - origin[1]), z - origin[2])) for x, y, z in self.v]
        uv = bm2.loops.layers.uv.new("UVMap")
        for mat, fl in self.f:
            try:
                face = bm2.faces.new([vs[i] for i, _ in fl])
            except ValueError:
                continue
            face.material_index = mat
            for l, (_, t) in zip(face.loops, fl):
                l[uv].uv = t
        bm2.to_mesh(me)
        ob = bpy.data.objects.new(name, me)
        for m in mats:
            ob.data.materials.append(m)
        ob.scale = (0.01, 0.01, 0.01)
        bpy.context.scene.collection.objects.link(ob)
        return ob


def export(ob, path):
    for o in bpy.context.scene.objects:
        o.select_set(False)
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, apply_unit_scale=True, bake_space_transform=False,
                             mesh_smooth_type="FACE", add_leaf_bones=False, use_mesh_modifiers=True)
    print("exported", path, len(ob.data.vertices), "verts")


# ------------------------------------------------------------------------------------------------ polyline helpers
class Line:
    def __init__(self, pts):              # [x, y, z, yaw deg]
        self.p = pts
        self.t = [0.0]
        for a_, b_ in zip(pts[:-1], pts[1:]):
            self.t.append(self.t[-1] + math.hypot(b_[0] - a_[0], b_[1] - a_[1]))
        self.L = self.t[-1]

    def at(self, t):
        t = min(max(t, 0.0), self.L)
        lo, hi = 0, len(self.t) - 1
        while hi - lo > 1:
            m = (lo + hi) // 2
            if self.t[m] <= t:
                lo = m
            else:
                hi = m
        a_, b_ = self.p[lo], self.p[hi]
        f = (t - self.t[lo]) / max(self.t[hi] - self.t[lo], 1e-6)
        x = a_[0] + (b_[0] - a_[0]) * f; y = a_[1] + (b_[1] - a_[1]) * f; z = a_[2] + (b_[2] - a_[2]) * f
        h = math.atan2(b_[1] - a_[1], b_[0] - a_[0])
        return x, y, z, h

    def dist(self, x, y):
        best = 1e18
        for a_, b_ in zip(self.p[:-1], self.p[1:]):
            ex, ey = b_[0] - a_[0], b_[1] - a_[1]
            tt = max(0.0, min(1.0, ((x - a_[0]) * ex + (y - a_[1]) * ey) / max(ex * ex + ey * ey, 1e-9)))
            best = min(best, math.hypot(x - a_[0] - tt * ex, y - a_[1] - tt * ey))
        return best


def frame(x, y, z, h, u, v, w):
    """UE local (u along, v across = UE local y, w up) at a point/heading -> UE world. In UE (left-handed) a yaw of h
    maps local +y to (-sin h, cos h) in world x/y, as for a standard rotation of the x/y plane."""
    return (x + u * math.cos(h) - v * math.sin(h), y + u * math.sin(h) + v * math.cos(h), z + w)


def smooth01(t):
    t = min(max(t, 0.0), 1.0)
    return t * t * (3 - 2 * t)



def offset_of(track, parent, t):
    x, y, _, _ = track.at(t)
    return parent.dist(x, y)

def lay_track(track, parent, timber_end):
    """panels along `track`; its sleepers dropped where the long timbers lie (t < timber_end); ballast sunk 4 cm and
    rails 4 mm where it still overlaps the parent's (offset < 3.6 m / 0.3 m)."""
    n = max(1, round(track.L / 1000.0))
    pitch = track.L / n
    for k in range(n):
        t0 = k * pitch
        for part in PARTS:
            if part["kind"] in ("sleeper", "small"):    # rail fastenings go with their sleeper
                tc = t0 + part["cx"] * pitch / 1000.0
                if tc < timber_end:
                    continue

            def fn(u, v, w, part=part, t0=t0):
                t = t0 + u * pitch / 1000.0
                x, y, z, h = track.at(t)
                sink = 0.0
                if parent is not None:
                    off = offset_of(track, parent, t)
                    if part["kind"] == "ballast":
                        sink = 4.0 * (1.0 - smooth01((off - 250.0) / 110.0))
                    elif part["kind"] in ("rail", "small"):
                        sink = 0.4 * (1.0 - smooth01(off / 30.0))
                return frame(x, y, z - 35.0 - sink, h, 0.0, v - RAIL_C, w)
            out.add(part, fn)

def child_lat(child, x, y, h):
    """signed lateral offset (left +) of the child's nearest point from (x, y) in heading h"""
    best, bp = 1e18, None
    for p in child.p:
        d = math.hypot(p[0] - x, p[1] - y)
        if d < best:
            best, bp = d, p
    return -(bp[0] - x) * math.sin(h) + (bp[1] - y) * math.cos(h)

def t_where(child, parent, limit):
    for i, p in enumerate(child.p):
        if parent.dist(p[0], p[1]) >= limit:
            return child.t[i]
    return child.L

def lever(parent, t, side):
    """point lever (Weichenbock): a timber block, an iron throw bar to the switch, a hand lever with its weight."""
    x, y, z, h = parent.at(t)
    sl, pl, rl = SLEEPER, PLATE, RAIL
    v0 = side * 255.0
    blk = lambda lx, ly, lz, sx, sy, sz, part, rot=0.0: (lambda u, v, w: frame(x, y, z - 35.0, h,
                                                        lx + ((u - part["cx"]) * math.cos(rot) - 0) * sx,
                                                        v0 + ly + (v - part["cy"]) * sy - RAIL_C,
                                                        lz + (w - part["min"][2]) * sz + (u - part["cx"]) * math.sin(rot) * sx))
    out.add(sl, blk(0.0, 0.0, 38.0, 2.0, 0.17, 1.6, sl))                          # base block 56 x 55 x 19
    out.add(rl, blk(0.0, -side * 120.0, 44.0, 0.002, 1.0, 0.25, rl))              # stub of the stand
    # throw bar to the track centre: a rail piece laid across (u <-> v swapped)
    def bar(u, v, w):
        return frame(x, y, z - 35.0, h, math.copysign(0.25, v0) * (v - rl["cy"]), v0 * (1 - (u / 1000.0)) - RAIL_C,
                     41.0 + (w - rl["min"][2]) * 0.2)
    out.add(rl, bar)
    def handle(u, v, w):                                                           # hand lever, 1 m, 40 deg up
        a_ = math.radians(40.0)
        r = u / 1000.0 * 100.0
        return frame(x, y, z - 35.0, h, -side * (v - rl["cy"]) * 0.3 - r * math.cos(a_) * 0.15, v0 + side * r * math.cos(a_) - RAIL_C,
                     58.0 + r * math.sin(a_) + (w - rl["min"][2]) * 0.3)
    out.add(rl, handle)
    def weight(u, v, w):
        return frame(x, y, z - 35.0, h, (u - pl["cx"]) * 2.6, v0 + side * 70.0 + (v - pl["cy"]) * 2.6 - RAIL_C,
                     58.0 + 64.0 + (w - pl["min"][2]) * 2.4)
    out.add(pl, weight)


# ===================================================================================================== depot throat
LAY = json.load(open(LAYOUT))


def child_side(child, parent):
    """+1 if the child ends to the parent's left (UE local +y at the parent's heading), else -1"""
    x, y = child.p[-1][0], child.p[-1][1]
    best, bt = 1e18, 0.0
    for t in [k * 25.0 for k in range(int(parent.L / 25.0) + 1)]:
        px, py, _, _ = parent.at(t)
        d = math.hypot(px - x, py - y)
        if d < best:
            best, bt = d, t
    px, py, _, h = parent.at(bt)
    return 1 if (-(x - px) * math.sin(h) + (y - py) * math.cos(h)) > 0 else -1


def t_at(line, pt):
    i = min(range(len(line.p)), key=lambda k: math.hypot(line.p[k][0] - pt[0], line.p[k][1] - pt[1]))
    return line.t[i]


def timbers_side(parent, t_from, t_to, child, side):
    sl = SLEEPER
    y0, y1 = sl["min"][1], sl["max"][1]
    t = t_from
    while t < t_to:
        x, y, z, h = parent.at(t)
        near = abs(child_lat(child, x, y, h))
        lo, hi = (-161.0, near + 161.0) if side > 0 else (-(near + 161.0), 161.0)

        def fn(u, v, w, x=x, y=y, z=z, h=h, lo=lo, hi=hi):
            vv = lo + (v - y0) / (y1 - y0) * (hi - lo)
            return frame(x, y, z - 35.0 + 0.3, h, u - sl["cx"], vv - RAIL_C, w)
        out.add(sl, fn)
        t += 62.0


for half in ("s", "n"):
    D = LAY["depot_throat"][half]
    T1 = D["T1"]
    yu = math.radians(D["yaw_u"])
    main = Line([[T1[0] + (k * 100.0 - 3000.0) * math.cos(yu), T1[1] + (k * 100.0 - 3000.0) * math.sin(yu), 0.0,
                  D["yaw_u"]] for k in range(0, 200)])
    T1_main = 3000.0
    lead, b1, b2 = Line(D["lead"]), Line(D["b1"]), Line(D["b2"])
    out = Out()
    sides = {}
    tz_lead = t_where(lead, main, 330.0)
    lay_track(lead, main, tz_lead)
    s_lead = child_side(lead, main)
    timbers_side(main, T1_main - 150.0, T1_main + tz_lead, lead, s_lead)
    lever(main, T1_main + 180.0, -s_lead)
    for br, T in ((b1, D["T2"]), (b2, D["T3"])):
        tz = t_where(br, lead, 330.0)
        lay_track(br, lead, tz)
        tb = t_at(lead, T)
        s_br = child_side(br, lead)
        timbers_side(lead, tb - 150.0, tb + tz, br, s_br)
        lever(lead, tb + 180.0, -s_br)
        sides[len(sides)] = (s_br, round(tz))
    ob = out.obj("SM_SPI_DepotThroat_" + half, MATS, origin=(T1[0], T1[1], 0.0))
    export(ob, OUT + "/SM_SPI_DepotThroat_%s.fbx" % half)
    print("throat %s: lead %.0f cm (side %d, timbers %.0f), branches %s" % (half, lead.L, s_lead, tz_lead, sides))

C = LAY["crossings"]
HEAD = RAIL["max"][2]                     # rail head, panel local z
rail_y = sorted(p["cy"] for p in PARTS if p["kind"] == "rail")
RAIL_IN = min(abs(PARTS[0]["min"][1]), 0)  # unused
# a sleeper's top face: its UVs as a linear function of the sleeper's local (x, y) -> plank wood
_top = None
for mat, fl in SLEEPER["faces"]:
    vs = [SLEEPER["verts"][i] for i, _ in fl]
    if min(v[2] for v in vs) > SLEEPER["max"][2] - 0.5:
        area = abs(sum(vs[k][0] * vs[(k + 1) % len(vs)][1] - vs[(k + 1) % len(vs)][0] * vs[k][1] for k in range(len(vs)))) / 2
        if _top is None or area > _top[0]:
            _top = (area, [(SLEEPER["verts"][i], uv) for i, uv in fl])
import numpy as np
_A = np.array([[p[0], p[1], 1.0] for p, _ in _top[1]])
_UV = np.array([uv for _, uv in _top[1]])
_M = np.linalg.lstsq(_A, _UV, rcond=None)[0]                 # 3 x 2
SX0, SX1, SY0, SY1 = SLEEPER["min"][0], SLEEPER["max"][0], SLEEPER["min"][1], SLEEPER["max"][1]


def wood_uv(fa, fb):
    """fa in [0,1] across the plank, fb in [0,1] along it -> a point on the sleeper's top texture"""
    x = SX0 + fa * (SX1 - SX0); y = SY0 + fb * (SY1 - SY0)
    r = np.array([x, y, 1.0]) @ _M
    return (float(r[0]), float(r[1]))


def plank_box(o, rail_yaw, u0, u1, vc, wdt, w0, w1):
    """a box plank along the rails: u0..u1 along, vc +- wdt/2 across, w0..w1 up (panel-local z); UE local -> world
    through the rail yaw; faces are wound later (recalc normals)."""
    h = math.radians(rail_yaw)
    P = {}
    for iu, uu in enumerate((u0, u1)):
        for iv, vv in enumerate((vc - wdt / 2.0, vc + wdt / 2.0)):
            for iw, ww in enumerate((w0, w1)):
                P[(iu, iv, iw)] = frame(0.0, 0.0, 0.0, h, uu, vv - RAIL_C, ww)
    base = len(o.v)
    keys = list(P)
    o.v += [P[k] for k in keys]
    ix = {k: base + n for n, k in enumerate(keys)}
    tiles = max(1, round((u1 - u0) / (SY1 - SY0)))          # one sleeper texture per ~3.2 m of plank
    quads = [((0, 0, 1), (1, 0, 1), (1, 1, 1), (0, 1, 1)), ((0, 0, 0), (0, 1, 0), (1, 1, 0), (1, 0, 0)),
             ((0, 0, 0), (1, 0, 0), (1, 0, 1), (0, 0, 1)), ((0, 1, 0), (0, 1, 1), (1, 1, 1), (1, 1, 0)),
             ((0, 0, 0), (0, 0, 1), (0, 1, 1), (0, 1, 0)), ((1, 0, 0), (1, 1, 0), (1, 1, 1), (1, 0, 1))]
    for q in quads:
        fl = []
        for k in q:
            fb = (k[0] * tiles) % 1.0001 if tiles > 1 else k[0]
            fa = k[1] if q[0][2] == q[1][2] == q[2][2] else k[2]
            fl.append((ix[k], wood_uv(fa, min(k[0] * 1.0, 1.0))))
        o.f.append((0, fl))


for c in C:
    o = Out()
    alpha = math.radians(c["lane_yaw"] - c["rail_yaw"])
    sa, ca = math.sin(alpha), math.cos(alpha)
    half = c["width"] / 2.0
    rows = []
    inner = 92.0 - 3.5 - 7.0                       # flangeway: 7 cm inside each rail head (~7 cm wide around +-92)
    nin = 5
    wi = 2 * inner / nin
    rows += [(-inner + wi * (k + 0.5), wi - 2.5) for k in range(nin)]
    outer0, outer1 = 92.0 + 3.5 + 6.0, 255.0
    nout = 5
    wo = (outer1 - outer0) / nout
    for sgn in (-1, 1):
        rows += [(sgn * (outer0 + wo * (k + 0.5)), wo - 2.5) for k in range(nout)]
    for vc, wdt in rows:
        uc = vc * ca / sa                          # the lane's band crosses this row at uc +- half/|sin a|, + 30 cm
        uh = half / abs(sa) + 30.0
        top = HEAD - 1.0 if abs(vc) < 92.0 else HEAD - 1.0 - (abs(vc) - 100.0) / 155.0 * 3.0   # outer planks fall 3 cm
        plank_box(o, c["rail_yaw"], uc - uh, uc + uh, vc, wdt, 40.0, top)
    ob = o.obj("SM_SPI_Crossing_" + c["id"], MATS)
    bmx = bmesh.new(); bmx.from_mesh(ob.data)
    bmesh.ops.recalc_face_normals(bmx, faces=bmx.faces)
    bmx.to_mesh(ob.data); bmx.free()
    export(ob, OUT + "/SM_SPI_Crossing_%s.fbx" % c["id"])
print("done")
