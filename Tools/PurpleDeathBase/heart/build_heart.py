"""The Living Heart (sketch H) as game meshes with its beat stored per vertex.
    blender.exe --background -t 8 --python build_heart.py      ->  Saved/PurpleFaction/base/heart/{fbx,tex,manifest.json}

Per vertex, in Unreal's axes (metres; the material makes centimetres of them):
    UV1..UV5  Fore.xyz, Main.xyz, Wave.xyz, WaveDelay       movement of the three muscles at curve value 1
    UV6..UV7  Sag.xyz, spare                                from the living shape to the dead one
    colour    R G B = blood of Fore, Main, Wave; A = dark throat
Every mesh of the building carries the same data, so eggs, load and ground move with the flesh below them.
V is written as 1 - v, because Unreal's FBX import turns it round. The curves are in heart_beat.hlsl and PDHeartBeat.cpp.
"""
import json, os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(HERE, "sketch"))
sys.argv = sys.argv[:1] + ["--"]                          # hearts.py would draw the letters it finds here
import hearts as S
from beat import *
OUT = r"D:\UE5Projects\RTS_Survival\Saved\PurpleFaction\base\heart"
FBX, TEX = os.path.join(OUT, "fbx"), os.path.join(OUT, "tex")
for d in (FBX, TEX): os.makedirs(d, exist_ok=True)
TRIS = [46000, 20000, 8000, 2800]
UE = np.array((1.0, -1.0, 1.0), np.float32)
info = {}


def packed(p, at=None):
    """Modes of the sketch gathered into three muscles. at = one place that moves the whole piece."""
    q = np.asarray(p if at is None else np.asarray(at, float)[None], float)
    n = len(q); out = {k: np.zeros((n, 3)) for k in ("fore", "main", "wave")}; blood = {k: np.zeros(n) for k in out}
    ph, wt = np.zeros(n), np.zeros(n)
    for v, g, sign, delay, c in field(q):
        k = "fore" if c is FORE else "main" if c is MAIN else "wave"
        out[k] += v; blood[k] = np.maximum(blood[k], g) if k != "wave" else blood[k] + g
        if k == "wave":
            w = np.linalg.norm(v, axis=1) + 1e-6 * g
            ph += w * delay; wt += w
    ph = np.where(wt > 1e-9, ph / np.maximum(wt, 1e-12), 0.3)
    if at is not None:
        m = len(p); out = {k: np.repeat(v, m, 0) for k, v in out.items()}; blood = {k: np.repeat(v, m) for k, v in blood.items()}; ph = np.repeat(ph, m)
    return out, blood, ph


FOLD = L.Noise(41, 0.32, 2)


def dead(p, m):
    """What is left of a point: chambers empty, pipes fallen in, all of it sunk to a third and spread a little."""
    q = p + 1.15 * m["fore"] + 1.2 * m["main"]
    z = np.maximum(q[:, 2] - 0.35, 0)
    low = np.minimum(q[:, 2], 0.35) + z * (0.27 + 0.07 * np.clip(FOLD(p * (1, 1, 0.4)), -1.3, 1.3)) * (1 - 0.025 * z)
    spread = 1 + 0.018 * np.minimum(z, 5)
    return np.stack([q[:, 0] * spread, q[:, 1] * spread, low], 1)


def store(o, p, at=None, dark=None, offset=(0, 0, 0), colour=None):
    m, b, ph = packed(p, at)
    if at is None:
        sag = dead(p, m) - p
    else:
        a = np.asarray(at, float)[None]; one, _, _ = packed(a); sag = np.repeat(dead(a, one) - a, len(p), 0)
    f, k, w, s = (m["fore"] * UE, m["main"] * UE, m["wave"] * UE, sag * UE)
    for i, (u, v) in enumerate(((f[:, 0], f[:, 1]), (f[:, 2], k[:, 0]), (k[:, 1], k[:, 2]), (w[:, 0], w[:, 1]), (w[:, 2], ph), (s[:, 0], s[:, 1]), (s[:, 2], ph * 0))):
        L.vertex_uv(o, "Beat%d" % (i + 1), np.stack([u, 1 - v], 1))
    rgba = np.stack([np.clip(b["fore"], 0, 1), np.clip(b["main"], 0, 1), np.clip(b["wave"], 0, 1), dark if dark is not None else np.zeros(len(p))], 1) if colour is None else colour
    L.point_colour(o, "Beat", rgba); masks = o.data.color_attributes.get("Masks")
    if masks: o.data.color_attributes.remove(masks)                # Unreal reads the first colours of a file, and these are only for the bake
    assert [a.name for a in o.data.color_attributes] == ["Beat"], o.name
    return m, b, ph, sag


def check_stored(o, m, sag, ph):
    index = np.empty(len(o.data.loops), np.int32); o.data.loops.foreach_get("vertex_index", index)
    for name, u, v in (("Beat1", m["fore"][:, 0], -m["fore"][:, 1]), ("Beat3", -m["main"][:, 1], m["main"][:, 2]), ("Beat5", m["wave"][:, 2], ph), ("Beat7", sag[:, 2], ph * 0)):
        a = np.empty(len(index) * 2, np.float32); o.data.uv_layers[name].data.foreach_get("uv", a); a = a.reshape(-1, 2)
        far = np.abs(a - np.stack([u, 1 - v], 1)[index]).max(); assert far < 1e-4, (o.name, name, far)
    print("STORED", o.name, "sag to", float(sag[:, 2].min()), flush=True)


def attribute(o, name):
    a = np.empty(len(o.data.vertices), np.float32); o.data.attributes[name].data.foreach_get("value", a); return a


def nearest(src, values, dst):
    from mathutils.kdtree import KDTree
    t = KDTree(len(src))
    for i, c in enumerate(src): t.insert(c, i)
    t.balance()
    return np.array([values[t.find(c)[1]] for c in dst])


def bake(high, low, name, size, extrusion):
    """Colour and normal of the painted sketch, and a mask: R occlusion, G vessels and folds, B horn."""
    from PIL import Image
    sc = bpy.context.scene; sc.render.engine = "CYCLES"; sc.cycles.device = "CPU"; sc.cycles.use_denoising = False
    if sc.world is None: sc.world = bpy.data.worlds.new("World")
    sc.world.light_settings.distance = 2.5
    s = sc.render.bake; s.use_selected_to_active = True; s.cage_extrusion = extrusion; s.max_ray_distance = 0.0; s.margin = 12; s.margin_type = "EXTEND"
    s.use_pass_direct = s.use_pass_indirect = False; s.use_pass_color = True
    skin = high.data.materials[0]
    t = bpy.data.materials.new("BakeTarget"); t.use_nodes = True; low.data.materials.clear(); low.data.materials.append(t); low.data.uv_layers.active_index = 0
    got = {}
    for kind, samples in (("DIFFUSE", 4), ("NORMAL", 4), ("AO", 48), ("EMIT", 2)):
        high.data.materials[0] = L.emission_material("Src" + name, "Masks") if kind == "EMIT" else skin
        im = bpy.data.images.new(name + kind, size, size, alpha=False, float_buffer=True); im.colorspace_settings.name = "Non-Color"
        node = t.node_tree.nodes.new("ShaderNodeTexImage"); node.image = im; t.node_tree.nodes.active = node
        sc.cycles.samples = samples; L.only(low, high)
        bpy.ops.object.bake(type=kind)
        d = np.empty(size * size * 4, np.float32); im.pixels.foreach_get(d); got[kind] = np.clip(d.reshape(size, size, 4)[::-1, :, :3], 0, 1)
        t.node_tree.nodes.remove(node); bpy.data.images.remove(im)
        print("BAKED", name, kind, got[kind].mean(axis=(0, 1)), flush=True)
    high.data.materials[0] = skin
    n = got["NORMAL"]; n[..., 1] = 1 - n[..., 1]
    c = got["DIFFUSE"]; c = np.where(c <= 0.0031308, 12.92 * c, 1.055 * np.maximum(c, 1e-6) ** (1 / 2.4) - 0.055)
    m = np.stack([got["AO"][..., 0], got["EMIT"][..., 1], got["EMIT"][..., 2]], -1)
    for k, a in (("D", c), ("N", n), ("M", m)):
        Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8), "RGB").save(os.path.join(TEX, "T_PD_%s_%s.png" % (name, k)))
    L.check_bake(os.path.join(TEX, "T_PD_%s_N.png" % name)); low.data.materials.clear()


def named(o, slot):
    o.data.materials.clear(); o.data.materials.append(bpy.data.materials.get(slot) or bpy.data.materials.new(slot))


def copy(o, name):
    c = o.copy(); c.data = o.data.copy(); c.name = c.data.name = name; bpy.context.collection.objects.link(c); return c


def error(p, m, b, ph, what):
    """Farthest that the packed movement is from that of the sketch, over one beat."""
    f, worst = field(p), []
    for t in np.arange(32) / 32:
        d, _ = pose(f, t)
        e = m["fore"] * key(t, FORE)[..., None] + m["main"] * key(t, MAIN)[..., None] + m["wave"] * key(t - ph, WAVE)[:, None]
        worst.append(np.linalg.norm(d - e, axis=1))
    w = np.max(worst, 0); info[what] = dict(worst_cm=float(w.max() * 100), p99_cm=float(np.percentile(w, 99) * 100)); print("ERROR", what, info[what], flush=True)


def reach(p, m, ph):
    d = np.stack([m["fore"] * key(t, FORE) + m["main"] * key(t, MAIN) + m["wave"] * key(t - ph, WAVE)[:, None] for t in np.arange(32) / 32])
    lo, hi = (p + d.min(0)).min(0) - p.min(0), (p + d.max(0)).max(0) - p.max(0)
    return [float(x) for x in lo], [float(x) for x in hi]


# ------------------------------------------------------------------------------------------------ sculpt
bpy.ops.wm.read_factory_settings(use_empty=True)
for x in (MODES, ANCHORS, RIGID): x.clear()
S.H()
body = bpy.data.objects["Body"]
P0 = L.coords(body).copy(); print("SCULPT", len(P0), L.triangles(body), flush=True)
a = body.data.attributes.new("rest", "FLOAT_VECTOR", "POINT"); a.data.foreach_set("vector", P0.ravel())
dark0 = attribute(body, "dark")
L.point_colour(body, "Masks", np.stack([dark0 * 0, np.clip(attribute(body, "vess") * 0.6 + attribute(body, "soft"), 0, 1), np.clip(attribute(body, "horn"), 0, 1), dark0 * 0 + 1], 1))
eggs = [(o, np.asarray(at, float)) for o, at in RIGID]
lumps = [o for o in bpy.data.objects if o.type == "MESH" and o.name not in ("Body",) and o not in [e[0] for e in eggs]]
print("EGGS", [list(e[1]) for e in eggs], "LUMPS", len(lumps), flush=True)

# ------------------------------------------------------------------------------------------------ body and its dead shape
low = copy(body, "SM_PD_LivingHeart")
import bmesh
bm = bmesh.new(); bm.from_mesh(low.data)
bmesh.ops.delete(bm, geom=[f for f in bm.faces if all(v.co.z < -0.22 for v in f.verts)], context="FACES"); bm.to_mesh(low.data); bm.free()
L.reduce_to(low, TRIS[0]); L.unwrap(low, 0.003, 66)
bake(body, low, "LivingHeart", 2048, 0.10)
lods = [low]
for i, n in enumerate(TRIS[1:], 1):
    c = copy(lods[-1], "SM_PD_LivingHeart_LOD%d" % i); L.reduce_to(c, n); lods.append(c)
for i, o in enumerate(lods):
    # Copied before anything is stored: Blender 4.0 shares the layers of a copy, and writing one writes both.
    husk = copy(o, "SM_PD_LivingHeart_Husk" + ("_LOD%d" % i if i else ""))
    p = L.coords(o).copy(); m, b, ph, sag = store(o, p, dark=nearest(P0, dark0, p)); named(o, "Flesh"); named(husk, "Flesh")
    if i == 0:
        error(p, m, b, ph, "body"); info["body_reach"] = reach(p, m, ph); info["body_bounds"] = [p.min(0).tolist(), p.max(0).tolist()]
        info["sag"] = [(p + sag).min(0).tolist(), (p + sag).max(0).tolist()]
    L.set_coords(husk, p + sag); store(husk, p + sag, at=(0, 0, -50.0), dark=nearest(P0, dark0, p))
    check_stored(o, m, sag, ph); L.export_fbx(os.path.join(FBX, husk.name + ".fbx"), [husk]); L.export_fbx(os.path.join(FBX, o.name + ".fbx"), [o])
    info[o.name] = [L.triangles(o), len(p)]

# ------------------------------------------------------------------------------------------------ eggs: one shape, three data sets
src, at0 = eggs[0]
L.set_coords(src, L.coords(src) - at0.astype(np.float32))
rise = attribute(src, "rise"); L.point_colour(src, "Masks", np.stack([rise * 0, rise, rise, rise * 0 + 1], 1))
egg_low = copy(src, "EggLow"); L.reduce_to(egg_low, 1500); L.unwrap(egg_low, 0.01, 60)
bake(src, egg_low, "HeartEgg", 512, 0.06)
info["eggs"] = []
for i, (o, at) in enumerate(eggs):
    for lod, n in enumerate((1500, 480)):
        e = copy(egg_low, "SM_PD_HeartEgg_%s%s" % ("ABC"[i], "_LOD1" if lod else "")); L.reduce_to(e, n)
        store(e, L.coords(e).copy(), at=at); named(e, "Egg"); L.export_fbx(os.path.join(FBX, e.name + ".fbx"), [e])
    info["eggs"].append((at * UE * 100).tolist())

# ------------------------------------------------------------------------------------------------ load in the bowl
parts = []
for o in lumps:
    L.only(o); bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    ore = o.data.materials[0].name.startswith("Ore"); p = L.coords(o).copy()
    bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT"); bpy.ops.mesh.edge_split(type="EDGE"); bpy.ops.object.mode_set(mode="OBJECT")
    q = L.coords(o).copy(); o.data.uv_layers.new(name="UVMap") if not o.data.uv_layers else None
    store(o, q, at=p.mean(0), colour=np.tile((1.0, 0, 0, 1) if ore else (0.0, 0, 0, 1), (len(q), 1))); named(o, "Load"); parts.append(o)
L.only(parts[0], *parts[1:]); bpy.ops.object.join(); parts[0].name = parts[0].data.name = "SM_PD_HeartLoad"
L.export_fbx(os.path.join(FBX, "SM_PD_HeartLoad.fbx"), [parts[0]]); info["load"] = L.triangles(parts[0])

# ------------------------------------------------------------------------------------------------ ground ring
g = np.random.default_rng(8); f6 = g.uniform(0, 6.28, 8)


def ring(nr, na):
    th = np.linspace(0, 2 * math.pi, na, endpoint=False)
    edge = 10.5 * (1 + 0.05 * np.sin(5 * th + f6[0]) + 0.035 * np.sin(9 * th + f6[1]) + 0.03 * np.abs(np.sin(11.5 * th + f6[2])))
    s = np.concatenate([np.linspace(0, 0.86, nr - 7), (0.90, 0.93, 0.955, 0.975, 0.99, 1.0, 1.0)])[:, None]
    r = 3.0 + s * (edge[None] - 3.0)
    wob = 0.25 * np.sin(6 * s + f6[3]) + 0.12 * np.sin(15 * s + f6[4]); v = np.abs(np.sin((th[None] + wob * s) * 11 / 2))
    h = 2.33 * (0.035 + 0.05 * SS(0.30, 0.0, v * (0.35 + s)) * SS(1.0, 0.8, s) + 0.06 * np.exp(-((s - 0.93) / 0.045) ** 2)) * np.sqrt(np.clip((1 - s) / 0.07, 0, 1))
    h[-1] = -0.6                                          # a skirt, so uneven ground shows no gap below the lip
    pts = np.stack([r * np.cos(th), r * np.sin(th), h], -1).reshape(-1, 3)
    i, j = np.meshgrid(np.arange(nr - 1), np.arange(na), indexing="ij"); k = (j + 1) % na
    return pts, np.stack([i * na + j, (i + 1) * na + j, (i + 1) * na + k, i * na + k], -1).reshape(-1, 4)


for lod, (nr, na) in enumerate(((34, 180), (20, 90))):
    p, q = ring(nr, na); o = L.new_object("SM_PD_HeartGround" + ("_LOD1" if lod else ""), p, q); o.data.uv_layers.new(name="UVMap")
    L.vertex_uv(o, "UVMap", p[:, :2] * (1, -1) / 6.4); m, b, ph, _ = store(o, p); named(o, "Ground")
    if not lod: info["ground"] = [L.triangles(o), p.min(0).tolist(), p.max(0).tolist()]; info["ground_reach"] = reach(p, m, ph)
    L.export_fbx(os.path.join(FBX, o.name + ".fbx"), [o])

# ------------------------------------------------------------------------------------------------ collision: hulls of the parts, in Unreal cm
def hull(points, name):
    o = L.hull(name, points, 26); v = L.coords(o) * UE * 100; bpy.data.objects.remove(o); return v.round(1).tolist()


def tube_points(path, radii):
    return np.concatenate([np.asarray(c, float) + r * 0.92 * d for c, r in zip(path, radii) for d in [fib(14)]])


H_ = []
H_.append(hull(tube_points([(1.0, 2.0, 4.9), (0.1, 0.5, 4.5), (-1.2, -1.4, 3.6), (-2.4, -3.4, 2.1)], [2.0, 2.8, 2.6, 1.3]), "main_l"))
H_.append(hull(tube_points([(3.0, 1.3, 4.2), (2.4, 0.0, 3.7), (1.0, -1.7, 2.9), (-0.8, -3.2, 2.0)], [1.7, 2.1, 1.7, 0.8]), "main_r"))
H_.append(hull(tube_points([(-2.6, 1.8, 5.3), (-3.0, 3.6, 4.3)], [1.4, 1.3]), "fore_l")); H_.append(hull(tube_points([(4.6, 1.6, 4.5), (4.6, 3.6, 3.6)], [1.3, 1.2]), "fore_r"))
for n, (pts, rs) in enumerate((([(0.6, 2.2, 6.0), (0.0, 2.9, 8.0), (-2.6, 3.9, 8.3)], [1.2, 1.1, 1.0]), ([(-2.6, 3.9, 8.3), (-5.6, 3.7, 6.0)], [1.0, 0.95]), ([(-5.6, 3.7, 6.0), (-7.0, 2.2, 2.4), (-7.6, 1.2, 0.1)], [0.95, 0.95, 1.1]),
                               ([(1.9, 2.2, 5.6), (3.0, 3.3, 7.6), (5.6, 4.0, 7.0)], [1.1, 0.95, 0.88]), ([(5.6, 4.0, 7.0), (7.4, 3.0, 4.0), (7.8, 1.7, 0.1)], [0.88, 0.88, 1.05]),
                               ([(1.2, 3.2, 5.2), (1.4, 5.0, 6.0), (1.0, 7.0, 3.6), (0.8, 7.8, 0.0)], [1.0, 0.9, 0.85, 1.0]))):
    H_.append(hull(tube_points(pts, rs), "pipe%d" % n))
H_.append(hull(np.concatenate([fib(40) * (5.6, 5.0, 1.0) + (0, 0.3, 0)]), "foot"))
H_.append(hull(tube_points([(*P(-58, 6.6)[:2], 0.3)], [1.9]) * (1, 1, 0.6), "bowl"))
for i, (_, at) in enumerate(eggs): H_.append(hull(tube_points([at - (0, 0, 1.2), at], [1.2, 1.5]), "cup%d" % i))
info["hulls"] = H_
info["bowl"] = (np.array(P(-58, 6.6, 0.45)) * UE * 100).tolist()
info["checks"] = {n: dict(p=(q * UE * 100).tolist()) for n, q in zip("ab", (L.coords(low)[0], L.coords(low)[-1]))}
json.dump(info, open(os.path.join(OUT, "manifest.json"), "w"), indent=1)
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "living_heart.blend"))
print("HEART_DONE", {k: v for k, v in info.items() if k not in ("hulls",)}, flush=True)
