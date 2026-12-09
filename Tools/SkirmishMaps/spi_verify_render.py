"""Blender (-b): render the r7 zones of SK_Spreeinsel from the as-built readback (spi_verify_readback.py): every mesh
the saved level places there (OBJ exports of the real assets, instance / component transforms, spline-mesh pieces bent
like UE's USplineMeshComponent), on the landscape heights coloured by the painted layers. Flat category colours
(no game materials): it shows geometry, layout and orientation, not the final look.

    blender -b --factory-startup -P spi_verify_render.py -- <verify dir> <out dir> [view ...]
"""
import bpy, bmesh, json, math, sys, os
import numpy as np
from mathutils import Matrix, Quaternion, Vector

a = sys.argv[sys.argv.index("--") + 1:]
VER, OUT = a[0], a[1]
ONLY = set(a[2:])
LAY = json.load(open("D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Spreeinsel/terrain/SPI_layout.json"))
J = json.load(open(VER + "/asbuilt_zones.json"))

# name -> (zone, target x, y, z, yaw (UE, 0 = looking north), pitch, distance, fov, ortho)
VIEWS = {
    "terraces_rts": ("terraces", -24500, 9500, 0, 0, -58, 9000, 55, None),
    "terraces_low": ("terraces", -26200, 6200, 0, 20, -32, 3200, 55, None),
    "terraces_top": ("terraces", -23750, 10000, 0, 0, -90, 30000, 0, 17500),
    "depot_rts": ("depot", -13500, -25000, 0, 0, -58, 8500, 55, None),
    "depot_throat_low": ("depot", -9000, -24700, 0, -25, -30, 3000, 55, None),
    "friedhof_rts": ("friedhof", -11500, -15700, 0, 0, -58, 7500, 55, None),
    "friedhof_low": ("friedhof", -12600, -17500, 0, 30, -30, 3200, 55, None),
    "x_ufer_low": ("x_ufer", -1800, -24000, 0, 30, -28, 1700, 55, None),
    "x_tram_low": ("x_tram", -26166, -24478, 0, 160, -28, 1700, 55, None),
}

COL = {"ground_Cobble": (0.42, 0.41, 0.40), "ground_Rubble": (0.55, 0.52, 0.48), "ground_Ash": (0.33, 0.32, 0.31),
       "ground_Glass": (0.36, 0.38, 0.40), "ground_Scrub": (0.40, 0.38, 0.24), "ground_Mud": (0.27, 0.23, 0.19),
       "lane_sett": (0.62, 0.62, 0.66), "ruin": (0.78, 0.70, 0.58), "foot": (0.50, 0.46, 0.42),
       "fence": (0.45, 0.27, 0.10), "pole": (0.12, 0.12, 0.14), "lamp": (1.0, 0.85, 0.3), "grave": (0.88, 0.88, 0.86),
       "gywall": (0.60, 0.56, 0.52), "rail": (0.30, 0.20, 0.12), "throat": (0.58, 0.18, 0.60),
       "deck": (0.80, 0.55, 0.25), "sign": (0.90, 0.10, 0.08), "tree": (0.25, 0.30, 0.12), "church": (0.72, 0.66, 0.6),
       "garden": (0.62, 0.62, 0.58), "chunk": (0.50, 0.47, 0.44), "other": (0.55, 0.55, 0.55)}


def category(label, mesh):
    m = mesh.rsplit("/", 1)[1]
    if "Lane_" in label: return "lane_sett"
    if "FarmFence" in m: return "fence"
    if "Pole" in m: return "lamp" if "Light" in label and "Lamp" in m else "pole"
    if "Gravestone" in m: return "grave"
    if "GraveWall" in m or "GatePost" in m: return "gywall"
    if "Railway_Track" in m: return "rail"
    if "DepotThroat" in m: return "throat"
    if "SPI_Crossing" in m: return "deck"
    if "Andreaskreuz" in m: return "sign"
    if "Tree" in label or "Willow" in m or "Tree" in m: return "tree"
    if "Church" in m: return "church"
    if "BerlinGarden" in m: return "garden"
    if "BerlinFoot" in m: return "foot"
    if "BerlinRuin" in m or "Ruin_" in label: return "ruin"
    if "DBK_" in m: return "chunk"
    return "other"


_OBJ = {}


def load_obj(mp):
    name = mp.rsplit("/", 1)[1]
    if name in _OBJ:
        return _OBJ[name]
    fn = VER + "/meshes/" + name + ".obj"
    vs, fs = [], []
    if os.path.exists(fn):
        for line in open(fn):
            if line.startswith("v "):
                _, x, y, z = line.split()[:4]
                vs.append((float(x), float(z), float(y)))          # OBJ (x, y-up, z) -> UE (x, y, z)
            elif line.startswith("f "):
                fs.append([int(t.split("/")[0]) - 1 for t in line.split()[1:]])
    _OBJ[name] = (np.array(vs, float).reshape(-1, 3), fs)
    return _OBJ[name]


def ue_matrix(t):
    w, x, y, z = t["quat"]
    R = Quaternion((w, x, y, z)).to_matrix().to_4x4()
    S = Matrix.Diagonal((t["scale"][0], t["scale"][1], t["scale"][2], 1.0))
    T = Matrix.Translation(Vector(t["loc"]))
    return T @ R @ S


class Acc:                                           # one merged mesh per category (fast to build and render)
    def __init__(self):
        self.v, self.f = {}, {}

    def add(self, cat, verts_ue, faces):
        V = self.v.setdefault(cat, [])
        F = self.f.setdefault(cat, [])
        base = sum(len(x) for x in V)
        V.append(verts_ue)
        F.extend([[base + i for i in f] for f in faces])

    def build(self):
        for cat, V in self.v.items():
            if not V:
                continue
            P = np.concatenate(V)
            P = P * np.array([0.01, -0.01, 0.01])        # UE cm, left-handed -> Blender m
            me = bpy.data.meshes.new(cat)
            me.from_pydata(P.tolist(), [], [list(reversed(f)) for f in self.f[cat]])
            me.validate(clean_customdata=False)
            ob = bpy.data.objects.new(cat, me)
            mat = bpy.data.materials.new(cat)
            mat.diffuse_color = (*COL.get(cat.split("|")[0], COL["other"]), 1.0)
            me.materials.append(mat)
            bpy.context.scene.collection.objects.link(ob)


def hermite(p0, m0, p1, m1, t):
    t2, t3 = t * t, t * t * t
    pos = (2 * t3 - 3 * t2 + 1) * p0 + (t3 - 2 * t2 + t) * m0 + (-2 * t3 + 3 * t2) * p1 + (t3 - t2) * m1
    der = (6 * t2 - 6 * t) * p0 + (3 * t2 - 4 * t + 1) * m0 + (-6 * t2 + 6 * t) * p1 + (3 * t2 - 2 * t) * m1
    return pos, der


def spline_piece(s):
    V, F = load_obj(s["mesh"])
    if not len(V):
        return None, None
    x0, x1 = V[:, 0].min(), V[:, 0].max()
    L = max(x1 - x0, 1e-3)
    p0, m0, p1, m1 = (np.array(s[k]) for k in ("start", "start_t", "end", "end_t"))
    t = (V[:, 0] - x0) / L
    pos, der = hermite(p0[None], m0[None], p1[None], m1[None], t[:, None])
    d = der / np.maximum(np.linalg.norm(der, axis=1, keepdims=True), 1e-6)
    up = np.array(s.get("up", [0.0, 0.0, 1.0]), float)
    right = np.cross(up, d)
    right /= np.maximum(np.linalg.norm(right, axis=1, keepdims=True), 1e-6)
    upv = np.cross(d, right)
    tt = t[:, None]
    sc = (1 - tt) * np.array(s.get("s0", [1, 1])) + tt * np.array(s.get("s1", [1, 1]))
    off = (1 - tt) * np.array(s.get("o0", [0, 0])) + tt * np.array(s.get("o1", [0, 0]))
    roll = (1 - t) * s.get("r0", 0.0) + t * s.get("r1", 0.0)
    cy, sy = V[:, 1] * sc[:, 0], V[:, 2] * sc[:, 1]
    ly = cy * np.cos(roll) - sy * np.sin(roll) + off[:, 0]
    lz = cy * np.sin(roll) + sy * np.cos(roll) + off[:, 1]
    local = pos + right * ly[:, None] + upv * lz[:, None]
    M = np.array(ue_matrix(s["world"]))
    W = (np.c_[local, np.ones(len(local))] @ M.T)[:, :3]
    return W, F


def ground(zone):
    x0, x1, y0, y1 = J["zones"][zone]
    ls = LAY["landscape"]
    Vn, q, c = ls["verts_x"], ls["quad_cm"], ls["corner"]
    H = (np.fromfile(LAY["files"]["height"], "<u2").reshape(Vn, Vn).astype(float) - 32768.0) * 100.0 / 128.0
    names = list(LAY["layers"])
    Wl = np.stack([np.fromfile(LAY["files"]["layers"][n], np.uint8).reshape(Vn, Vn) for n in names])
    step = 2
    i0, i1 = int((x0 - 1500 - c[0]) / q), int((x1 + 1500 - c[0]) / q)
    j0, j1 = int((y0 - 1500 - c[1]) / q), int((y1 + 1500 - c[1]) / q)
    i0, j0 = max(i0, 0), max(j0, 0)
    i1, j1 = min(i1, Vn - 1), min(j1, Vn - 1)
    ii = list(range(i0, i1 + 1, step))
    jj = list(range(j0, j1 + 1, step))
    acc = {}
    idx = {}
    verts = []
    for b, j in enumerate(jj):
        for a_, i in enumerate(ii):
            idx[(a_, b)] = len(verts)
            verts.append((c[0] + i * q, c[1] + j * q, H[j, i]))
    verts = np.array(verts)
    for b in range(len(jj) - 1):
        for a_ in range(len(ii) - 1):
            k = int(np.argmax(Wl[:, jj[b], ii[a_]]))
            cat = "ground_" + names[k].replace("Berlin", "")
            acc.setdefault(cat, []).append([idx[(a_, b)], idx[(a_ + 1, b)], idx[(a_ + 1, b + 1)], idx[(a_, b + 1)]])
    for cat, faces in acc.items():
        P = verts * np.array([0.01, -0.01, 0.01])
        me = bpy.data.meshes.new(cat)
        me.from_pydata(P.tolist(), [], [list(reversed(f)) for f in faces])
        ob = bpy.data.objects.new(cat, me)
        mat = bpy.data.materials.new(cat)
        mat.diffuse_color = (*COL[cat], 1.0)
        me.materials.append(mat)
        bpy.context.scene.collection.objects.link(ob)


def build(zone):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    ground(zone)
    acc = Acc()
    n = 0
    for it in J["items"]:
        if zone not in it["zones"]:
            continue
        V, F = load_obj(it["mesh"])
        if not len(V):
            continue
        M = np.array(ue_matrix(it))
        W = (np.c_[V, np.ones(len(V))] @ M.T)[:, :3]
        acc.add(category(it["label"], it["mesh"]), W, F)
        n += 1
    for s in J["splines"]:
        if zone not in s["zones"]:
            continue
        W, F = spline_piece(s)
        if W is not None:
            acc.add(category(s["label"], s["mesh"]), W, F)
            n += 1
    acc.build()
    return n


def render(name, v):
    zone, tx, ty, tz, yaw, pitch, dist, fov, ortho = v
    sc = bpy.context.scene
    cam = bpy.data.cameras.new("cam")
    yr, pr = math.radians(yaw), math.radians(pitch)
    fwd = Vector((math.cos(yr) * math.cos(pr), math.sin(yr) * math.cos(pr), math.sin(pr)))
    eye_ue = Vector((tx, ty, tz)) - fwd * dist
    co = bpy.data.objects.new("cam", cam)
    sc.collection.objects.link(co)
    co.location = (eye_ue.x * 0.01, -eye_ue.y * 0.01, eye_ue.z * 0.01)
    d = Vector((fwd.x, -fwd.y, fwd.z))
    co.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
    if ortho:
        cam.type = "ORTHO"
        cam.ortho_scale = ortho * 0.01
        co.rotation_euler = (0.0, 0.0, -math.pi / 2)           # north (UE +x) up in the image
    else:
        cam.angle = math.radians(fov)
    cam.clip_end = 2000.0
    sc.camera = co
    sc.render.engine = "BLENDER_WORKBENCH"
    sh = sc.display.shading
    sh.light = "STUDIO"
    sh.color_type = "MATERIAL"
    sh.show_shadows = True
    sh.shadow_intensity = 0.55
    sh.show_cavity = True
    sh.cavity_type = "WORLD"
    sc.display.light_direction = (0.35, -0.45, 0.82)
    sc.render.resolution_x, sc.render.resolution_y = (1600, 1600) if ortho else (1600, 900)
    sc.render.filepath = OUT + "/" + name + ".png"
    bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(co)


os.makedirs(OUT, exist_ok=True)
by_zone = {}
for name, v in VIEWS.items():
    if ONLY and name not in ONLY:
        continue
    by_zone.setdefault(v[0], []).append((name, v))
for zone, views in by_zone.items():
    n = build(zone)
    print("zone %s: %d pieces" % (zone, n))
    for name, v in views:
        render(name, v)
        print("rendered", name)
