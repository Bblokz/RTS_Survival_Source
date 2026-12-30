"""The Nest (sketch E, version B "Lit cups") as game meshes and skin.
    blender.exe --background -t 6 --python build_nest.py [-- nobake]     ->  Saved/PurpleFaction/base/nest/{fbx,tex,shape.npz,mesh.json}

Shape, paint and movement are those of the sketch: 02_nest_motion/B.npz, render.py (skin) and motion.py (layers). Only the hatch is another one: the
egg of the game tears open inside its cup, so the cup presses softly instead of throwing the egg out.
UV0 = skin.  UV1 = column in the movement textures, 1 - delay of the heartbeat (in beats).  UV2 = cup number * 2 + how much of the cup's light it has, height in the cup."""
import json, math, os, sys
sys.dont_write_bytecode = True
ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
sys.argv = ["blender", "--"]
ROOT = r"D:\UE5Projects\RTS_Survival\Saved\PurpleFaction"; SKETCH = os.path.join(ROOT, r"concepts\buildings"); MOTION = os.path.join(SKETCH, "02_nest_motion"); OUT = os.path.join(ROOT, r"base\nest")
sys.path.insert(0, os.path.join(SKETCH, "01_heart")); sys.path.insert(1, MOTION)
from lib import *
import motion
from mathutils.kdtree import KDTree
FBX, TEX = os.path.join(OUT, "fbx"), os.path.join(OUT, "tex")
TRIS, SIZE, NAME, LIT_MAX = [None, 3900, 1900, 900], 2048, "SM_PD_Nest", 1.5
z = np.load(os.path.join(MOTION, "B.npz")); REST, F, UV_MASK, MASK = z["rest"].astype(float), z["faces"], z["uv"], z["tex"].astype(np.float32); N = len(REST); CLIPS = json.loads(str(z["clips"])); CUPS = json.loads(str(z["cups"]))
bpy.ops.wm.read_factory_settings(use_empty=True)

# ------------------------------------------------------------------------------------------------ movement: idle, regrow, hatch, cut off, one row of swell
nest = motion.Nest("B"); HATCH_SECONDS, HATCH_RATE = 2.9, 10                       # the clip of the egg lasts 2.9 s and it is open after 1.6 s
assert np.abs(nest.rest - REST).max() < 1e-5


def hatch(t):
    press = motion.keys(t, [(0, 0), (.4, .22), (.7, .12), (1.05, .34), (1.3, .22), (1.6, .30), (2.1, 0), (2.9, 0)]); slack = motion.keys(t, [(0, 0), (1.5, 0), (2.4, 1.10), (2.9, 1.0)])
    return nest.cup(slack, press, .8 * motion.ss(0, .3, t) * (1 - motion.ss(1.5, 2.0, t)), t * 1.6)


rows, clips = [], {}
def add(name, seconds, rate, make, loop=False): k = int(round(seconds * rate)) + (0 if loop else 1); clips[name] = [len(rows), k, rate]; rows.extend(make(i / rate) for i in range(k))
add("idle", nest.idle_s, 6, nest.idle, True); add("regrow", motion.REGROW, 8, nest.regrow); add("hatch", HATCH_SECONDS, HATCH_RATE, hatch); add("cut", motion.CUT, 6, nest.cut); clips["swell"] = [len(rows), 1, 1]; rows.append(nest.swell())
R = np.array(rows); first, last = (lambda c: clips[c][0]), (lambda c: clips[c][0] + clips[c][1] - 1)
print("JOIN regrow start to hatch end %.4f m" % np.abs(R[first("regrow")] - R[last("hatch")]).max()); R[last("hatch")] = R[first("regrow")]; R[last("regrow")] = R[first("hatch")] = R[first("cut")] = 0
for name in ("idle", "regrow", "hatch", "cut"): a, k, r = clips[name]; print("CLIP", name, clips[name], "largest %.2f m" % np.linalg.norm(R[a:a + k], axis=2).max(), "fastest %.2f m/s" % (np.linalg.norm(np.diff(R[a:a + k], axis=0), axis=2).max() * r))
MOVING = np.nonzero(np.linalg.norm(R[:, :N], axis=2).max(0) > .003)[0]; column = np.full(N, len(MOVING)); column[MOVING] = np.arange(len(MOVING))

# The eggs are parts of their own: the building moves them with these numbers, so they must say the same as the last two columns.
delay = nest.swell_delay(); eggs = []
for j, (at, up, r) in enumerate(CUPS):
    e = N + j; idle = R[int(round(clips["idle"][1] / 4)), e] / math.sin(motion.TAU * round(clips["idle"][1] / 4) / clips["idle"][1]); cut = R[last("cut"), e]; far = 0.0
    for i in range(clips["idle"][1]): far = max(far, np.abs(R[i, e] - idle * math.sin(motion.TAU * i / clips["idle"][1])).max())
    for i in range(clips["cut"][1]): far = max(far, np.abs(R[first("cut") + i, e] - cut * motion.keys(i / 6, [(0, 0), (.5, -.05), (2.9, 1.06), (4.0, 1.0)])).max())
    print("EGG", j, "idle", idle, "swell", R[-1, e], "cut", cut, "delay %.3f" % delay[e], "formula off by %.4f m" % far); assert far < .004
    eggs.append(dict(at=at, up=unit(up).tolist(), radius=r, idle=idle.tolist(), swell=R[-1, e].tolist(), cut=cut.tolist(), delay=float(delay[e])))
np.savez(os.path.join(OUT, "shape.npz"), rest=REST, faces=F, moving=MOVING, offset=R[:, MOVING])
DEAD = REST + R[last("cut"), :N] + R[first("regrow"), :N]

# ------------------------------------------------------------------------------------------------ skin
o = L.new_object("Skin", REST, F); me = o.data; assert len(me.polygons) == len(F); me.polygons.foreach_set("use_smooth", np.ones(len(F), bool)); L.only(o)
old = me.uv_layers.new(name="UVMap"); old.data.foreach_set("uv", UV_MASK.astype(np.float32).ravel()); old.active_render = True
me.uv_layers.new(name="Skin"); me.uv_layers["Skin"].active = True; bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT")
bpy.ops.uv.smart_project(angle_limit=1.25, island_margin=0.0015, area_weight=0.3); bpy.ops.uv.select_all(action="SELECT"); bpy.ops.uv.average_islands_scale(); bpy.ops.uv.pack_islands(rotate=True, margin_method="ADD", margin=0.0018); bpy.ops.object.mode_set(mode="OBJECT")
uv = np.empty(len(me.loops) * 2, np.float32); me.uv_layers["Skin"].data.foreach_get("uv", uv); UV0 = uv.reshape(-1, 3, 2); order = np.empty(len(me.loops), np.int32); me.loops.foreach_get("vertex_index", order); assert (order.reshape(-1, 3) == F).all()
a, b = UV0[:, 1] - UV0[:, 0], UV0[:, 2] - UV0[:, 0]; p = REST[F]; world = np.linalg.norm(np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]), axis=1).sum(); flat = np.abs(a[:, 0] * b[:, 1] - a[:, 1] * b[:, 0]).sum(); pixels = SIZE * (flat / world) ** .5
split = len(np.unique(np.round(np.c_[F.ravel(), UV0.reshape(-1, 2) * 1e5]), axis=0)); print("UV used %.2f, pixels a metre %.0f, vertices with seams %d" % (flat / 2, pixels, split), flush=True)


def bake():
    """The painted skin of render.py: D colour, N relief, M (R roughness, G metal, B where light comes out / LIT_MAX)."""
    from PIL import Image
    text = open(os.path.join(MOTION, "render.py"), encoding="utf8").read(); text = text[text.index("class N:"):text.index("def egg_mat")]
    class D: tex = MASK
    space = dict(globals(), D=D, OPT={}, DUSK=False, MODE="", PURPLE=((1, 1, 1),) * 2, RED=((1, 1, 1),) * 2); exec(text, space); kept = {}
    space["N"].glow = lambda self, colour, amount: (kept.update(amount=amount), self.m)[1]; m = space["nest_mat"](); me.materials.append(m); t = m.node_tree; s = t.nodes["Principled BSDF"]
    for k, v in (("light", np.full(N, 1 / 2.1)), ("hue", np.ones(N))): me.attributes.new(k, "FLOAT", "POINT").data.foreach_set("value", v.astype(np.float32))      # 2.1 = the power render.py puts on it
    me.attributes.new("rest", "FLOAT_VECTOR", "POINT").data.foreach_set("vector", REST.astype(np.float32).ravel())
    out = next(n for n in t.nodes if n.type == "OUTPUT_MATERIAL"); e, tex = t.nodes.new("ShaderNodeEmission"), t.nodes.new("ShaderNodeTexImage"); t.nodes.active = tex; sc = bpy.context.scene; sc.render.engine = "CYCLES"; sc.cycles.device = "CPU"; sc.cycles.use_denoising = False
    k = sc.render.bake; k.use_selected_to_active = False; k.margin = 0; got = {}
    for what in ("Base Color", "Roughness", "Metallic", "lit", "cover", "NORMAL"):
        im = bpy.data.images.new(what, SIZE, SIZE, alpha=False, float_buffer=True); im.colorspace_settings.name = "Non-Color"; sc.cycles.samples = 8; tex.image = im; t.links.new((s if what == "NORMAL" else e).outputs[0], out.inputs["Surface"])
        for l in list(e.inputs[0].links): t.links.remove(l)
        if what == "lit": t.links.new(kept["amount"], e.inputs[0])
        elif what in s.inputs: t.links.new(s.inputs[what].links[0].from_socket, e.inputs[0])
        else: e.inputs[0].default_value = (1, 1, 1, 1)
        me.uv_layers["Skin"].active = True; bpy.ops.object.bake(type="NORMAL" if what == "NORMAL" else "EMIT"); d = np.empty(SIZE * SIZE * 4, np.float32); im.pixels.foreach_get(d); got[what] = d.reshape(SIZE, SIZE, 4)[::-1, :, :3].copy(); print("BAKED", what, got[what].mean((0, 1)), got[what].max(), flush=True)
    n = got["NORMAL"]; n[..., 1] = 1 - n[..., 1]; c = np.clip(got["Base Color"], 0, 1); c = np.where(c <= .0031308, 12.92 * c, 1.055 * np.maximum(c, 1e-6) ** (1 / 2.4) - .055); mask = np.stack([got["Roughness"][..., 0], got["Metallic"][..., 0], got["lit"][..., 0] / LIT_MAX], -1)
    for k, x in (("D", c), ("N", n), ("M", mask)): Image.fromarray((np.clip(x, 0, 1) * 255 + .5).astype(np.uint8), "RGB").save(os.path.join(TEX, "raw_%s.png" % k))
    Image.fromarray(got["cover"][..., 0] < .99).save(os.path.join(TEX, "raw_empty.png"))


if "nobake" not in ARGS: bake()
bpy.data.objects.remove(o)


# ------------------------------------------------------------------------------------------------ meshes
def level(name, points, faces, uv0):
    o = L.new_object(name, points, faces); assert len(o.data.polygons) == len(faces), name
    o.data.polygons.foreach_set("use_smooth", np.ones(len(faces), bool)); o.data.uv_layers.new(name="Skin", do_init=False).data.foreach_set("uv", uv0.astype(np.float32).ravel()); o.data.uv_layers["Skin"].active_render = True; return o


tree = KDTree(N); [tree.insert(p, i) for i, p in enumerate(REST)]; tree.balance()


def coarser(target):
    """Reduced mesh, every corner then moved to the nearest vertex of the finest one, whose column it reads."""
    o = level("Work", REST, F, UV0); L.reduce_to(o, target); me = o.data; p = L.coords(o); f = np.empty(len(me.loops), np.int32); me.loops.foreach_get("vertex_index", f); near = np.array([tree.find(c)[1] for c in p]); uv = np.empty(len(f) * 2, np.float32); me.uv_layers[0].data.foreach_get("uv", uv); uv = uv.reshape(-1, 3, 2)
    f = near[f.reshape(-1, 3)]; ok = (f[:, 0] != f[:, 1]) & (f[:, 1] != f[:, 2]) & (f[:, 2] != f[:, 0]); f, uv = f[ok], uv[ok]; _, once = np.unique(np.sort(f, 1), axis=0, return_index=True); once.sort(); print("LEVEL", target, "->", len(once), "farthest snap %.3f m" % np.linalg.norm(REST[near] - p, axis=1).max(), flush=True); bpy.data.objects.remove(o); return f[once], uv[once]


hulls = []
def hull_of(points): name = "UCX_%s_%02d" % (NAME, len(hulls)); o = L.hull(name, points, 20); o.name = name; hulls.append(o)
P = REST; r = np.hypot(P[:, 0], P[:, 1]); hull_of(P[(r < 3.35) & (P[:, 2] < 1.15)]); near = nest.cd[:N]                                # the body with its pegs, then each cup
for j in (0, 1): hull_of(P[(nest.cupid[:N] == j) & (near < 1.75) & (P[:, 2] > .9)])
info = dict(levels=[])
for k, target in enumerate(TRIS):
    f, uv = (F, UV0) if target is None else coarser(target); ids = np.unique(f); m = np.full(N, -1); m[ids] = np.arange(len(ids)); end = "" if k == 0 else "_LOD%d" % k
    for name, shape in ((NAME, REST), (NAME + "_Husk", DEAD)):
        o = level(name + end, shape[ids], m[f], uv); L.vertex_uv(o, "Place", np.stack([column[ids], 1 - delay[ids]], 1)); L.vertex_uv(o, "Cup", np.stack([z["cupid"][ids] * 2.0 + z["cupw"][ids], z["cuph"][ids]], 1)); o.data.materials.append(bpy.data.materials.get("Nest") or bpy.data.materials.new("Nest"))
        L.export_fbx(os.path.join(FBX, name + end + ".fbx"), [o] + (hulls if k == 0 and name == NAME else [])); bpy.data.objects.remove(o)
    info["levels"].append(len(f))
json.dump(dict(info, hulls=len(hulls), pixels_a_metre=round(pixels), clips=clips, eggs=eggs, lit_max=LIT_MAX), open(os.path.join(OUT, "mesh.json"), "w"), indent=1)
print("NEST_DONE", info["levels"], "hulls", len(hulls), "size", REST.min(0), REST.max(0), "dead", DEAD.min(0), DEAD.max(0), flush=True)
