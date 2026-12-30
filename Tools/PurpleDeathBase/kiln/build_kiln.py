"""The Glass Kiln (sketch D) with its Horn bow (06_glass_kiln_spine/B.py) as game meshes.
    blender.exe --background -t 8 --python build_kiln.py -- body|bow [nobake]     ->  Saved/PurpleFaction/base/kiln/{fbx,tex,bow.json,body.json}

The sculpted parts come from the script of the sketch, at rest. Every part gets a light copy; colour, relief and light are baked from the sculpted one.
Light: R = grooves that shine purple while the bow is drawn, G = red bud where the next spine grows, B = embers in the sockets.
Bow = skinned mesh (json for ue_kiln_assets.py). Its cords follow three bones each (end, middle, end), so they stay straight lines between moving ends."""
import json, math, os, sys, time
sys.dont_write_bytecode = True
ARGS = sys.argv[sys.argv.index("--") + 1:]; sys.argv = ["blender", "--"]
ROOT = r"D:\UE5Projects\RTS_Survival\Saved\PurpleFaction"; SKETCH = os.path.join(ROOT, r"concepts\buildings\06_glass_kiln_spine"); OUT = os.path.join(ROOT, r"base\kiln")
SCRIPT = open(os.path.join(SKETCH, "B.py"), encoding="utf8").read(); cut = SCRIPT.index('\ngo("B"'); __file__ = os.path.join(SKETCH, "B.py")
exec(compile(SCRIPT[:cut], __file__, "exec"))
from mathutils import noise
from mathutils.kdtree import KDTree
WHAT = ARGS[0]; SIZE = 2048; T0 = time.time()
TRIS = dict(body=[None, 4600, 2200, 1000], bow=[None, 4300, 2000, 900])[WHAT]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.app.handlers.depsgraph_update_post.clear()


class Part:
    """One sculpted piece, moved into the space of its mesh. weights(points) -> {bone: share}. light(points, normals) -> n x 3."""
    def __init__(self, name, o, target, group, weights=None, light=None, matrix=None):
        bpy.context.view_layer.update(); m = np.array(o.matrix_world); m = m if matrix is None else np.array(matrix) @ m
        o.matrix_world = Matrix(); L.set_coords(o, L.coords(o) @ m[:3, :3].T + m[:3, 3]); o.data.transform(Matrix()); self.name, self.high, self.target, self.group = name, o, target, group
        me = o.data; me.calc_loop_triangles(); c = L.coords(o).astype(float); c -= c.mean(0); t = np.array([v.vertices[:] for v in me.loop_triangles]); inside = np.einsum("ij,ij->", c[t[:, 0]], np.cross(c[t[:, 1]], c[t[:, 2]])) / 6
        if inside < 0: me.flip_normals(); print("TURNED outward", name, "%.2f m3" % inside, flush=True)          # cords of the sketch show their inside
        if "rest" not in me.attributes: me.attributes.new("rest", "FLOAT_VECTOR", "POINT").data.foreach_set("vector", L.coords(o).ravel())
        for n in ("rim", "charge", "wound"):
            if n not in me.attributes: me.attributes.new(n, "FLOAT", "POINT")
            if n != "rim": me.attributes[n].data.foreach_set("value", np.zeros(len(me.vertices), np.float32))
        p = L.coords(o); c = np.zeros((len(p), 3)) if light is None else light(p, L.normals(o)); a = me.attributes.new("light", "FLOAT_COLOR", "POINT")
        a.data.foreach_set("color", np.column_stack([np.clip(c / 2, 0, 1), np.ones(len(p))]).astype(np.float32).ravel()); self.weights = weights
        q = o.copy(); q.data = o.data.copy(); bpy.context.collection.objects.link(q); L.reduce_to(q, target); self.low = q
        print("PART", name, len(p), "->", len(q.data.polygons), flush=True)


def fine(o):
    """Smoother ball for the crust of the light."""
    L.apply_modifier(o, "SUBSURF", levels=3, render_levels=3); return o


def mottle(p, scale, low, high, a, b, seed=0.0):
    n = np.array([noise.fractal(Vector((x * scale + seed, y * scale, z * scale)), 1.0, 2.0, 4) for x, y, z in p.tolist()]) * .5 + .5
    return a + (b - a) * SS(low, high, n)


# ------------------------------------------------------------------------------------------------ the parts, as make() of the sketch builds them
parts, info = [], {}
if WHAT == "body":
    k = Kiln("kilnB", root_r=1.45, sides=False, root=(0, .4), top=TOP)
    parts.append(Part("Flesh", k.o, 5200, "flesh"))
    for i, (o, at, n) in enumerate(k.plates): parts.append(Part("Plate%d" % i, o, 340, "glass"))
    for i, o in enumerate(k.horns): parts.append(Part("Horn%d" % i, o, 260, "glass"))
    lamps = [o for o in bpy.data.objects if o.type == "MESH" and o.data.materials and o.data.materials[0].name.startswith("Sock")]; assert len(lamps) == 4
    for i, o in enumerate(lamps): parts.append(Part("Ember%d" % i, fine(o), 90, "lamp", light=lambda p, n: np.column_stack([0 * p[:, 0], 0 * p[:, 0], mottle(p, 1.6, .40, .66, .10, 1.7) * np.clip(n[:, 2] * 1.3, .1, 1)])))
else:
    f, polished = living(), glass("SpineGlass", .17, (.17, .145, .16, 1)); red, _ = lamp_mat(RED, "Bud")
    yoke = cached("yokeB", flesh_b, f); FINE = {"Beam": 1.0}

    def yoke_light(p, n):
        y, side = np.abs(p[:, 1]), np.sign(p[:, 1]); ang = np.arctan2(p[:, 2] - 1.22 - .14 * y, p[:, 0] - .15 - .13 * y)
        g = np.clip(-np.cos(6 * (ang - .8 * y * side)), 0, 1) ** 4 * SS(.7, 1.1, y) * SS(3.5, 3.0, y)
        ph = np.arctan2(p[:, 1], p[:, 0]); foot = np.clip(-np.cos(8 * (ph - .4 * p[:, 2])), 0, 1) ** 4 * SS(1.0, .5, p[:, 2])
        c = np.zeros((len(p), 3)); c[:, 0] = (g * .95 + foot * .2) * mottle(p, 1.1, .36, .66, .25, 1.9); return c

    def beam(p): w = SS(.15, .9, p[:, 2]); return {"root": 1 - w, "Beam": w}
    only = lambda bone: lambda p: {bone: np.ones(len(p))}
    parts.append(Part("Yoke", yoke, 3700, "flesh", beam, yoke_light))
    ends = {}
    for s, side in ((-1, "A"), (1, "B")):
        o = sweep([(-.1, s * -.5, -.1), (.75, s * 1.5, .22), (.95, s * 3.5, .58), tuple(TIP * (1, s, 1))], [1.02, .92, .62, .24], polished, facets(6, 1.8 * s, 7, .16, 3 + s), 120, 60, rim=growth(7))
        o.matrix_world = Matrix.Translation(PIV * (1, s, 1)); parts.append(Part("Horn" + side, o, 620, "glass", only("Horn" + side))); ends[side] = (PIV + TIP) * (1, s, 1)
        w = solid("ball", tuple(ends[side]), (.66, .66, .62), f); parts.append(Part("Wrap" + side, w, 90, "flesh", only("Horn" + side)))
    for i, (at, n, up, w, h) in enumerate((((-.1, 1.35, 2.2), (-.35, .1, 1), (0, 1, 0), .62, .62), ((-.1, -1.35, 2.2), (-.35, -.1, 1), (0, -1, 0), .62, .62), ((-7.15, 0, 2.45), (-1, 0, .5), (0, 0, 1), .62, .66),
                                           ((-5.3, .62, 1.7), (0, 1, .35), (-1, 0, 0), .42, .7), ((-5.3, -.62, 1.7), (0, -1, .35), (-1, 0, 0), .42, .7))):
        parts.append(Part("Shard%d" % i, plate([(-w, -h), (w, -h * .9), (w * 1.05, h * .5), (0, h * 1.15), (-w, h * .6)], .32, frame(at, n, up, 1.2), polished, seed=90 + i, scars=7), 110, "glass", only("Beam")))
    nock = np.array((N0, 0, H))

    def cord(name, r, seed, a, bones, target, fat, ends_, strength):
        c = Cord(r, f, seed=seed); c.set(np.eye(4), a, nock, fat, ends_); at, way = np.asarray(a, float), nock - np.asarray(a, float); g = c.gr.copy()

        def share(p):
            z = np.clip((p - at) @ way / (way @ way), 0, 1); return {bones[0]: (1 - z) ** 2, bones[1]: 2 * z * (1 - z), "Nock": z ** 2}
        parts.append(Part(name, c.o, target, "flesh", share, lambda p, n: np.column_stack([g * strength * mottle(p, 1.1, .36, .66, .5, 1.9), 0 * g, 0 * g]))); return ((at + nock) / 2).tolist()
    mids = {s: cord("Cord" + s, .17, q, ends[s], ("End" + s, "Mid" + s), 330, 1.0, .7, .75) for s, q in (("A", 1), ("B", 5))}
    back = (-6.4, 0, H - .05); mids["Pull"] = cord("Pull", .34, 9, back, ("Beam", "MidPull"), 360, .85, .35, .6)
    parts.append(Part("Knot", solid("ball", tuple(nock), (.95,) * 3, f), 130, "flesh", only("Nock")))
    parts.append(Part("Bud", fine(solid("ball", (N0 + .26, 0, H + .06), (.80,) * 3, red)), 130, "lamp", only("Nock"), lambda p, n: np.column_stack([0 * p[:, 0], mottle(p, 2.3, .36, .62, .25, 1.8), 0 * p[:, 0]])))
    spine = point(PT, .74, polished, 0, .0, 7, sides=6, root=.62); lay = np.array([[0, 0, 1, N0 + .15], [0, -1, 0, 0], [1, 0, 0, H], [0, 0, 0, 1.]]); spine.matrix_world = Matrix(lay.tolist())
    parts.append(Part("Spine", spine, 460, "glass", only("Spine")))
    # The spine hangs in the bow as far back as the drawn string takes it when it flies off.
    BONES = [("root", "", (0, 0, 0)), ("Beam", "root", (0, 0, 1.2)), ("HornA", "Beam", PIV * (1, -1, 1)), ("HornB", "Beam", PIV), ("EndA", "HornA", ends["A"]), ("EndB", "HornB", ends["B"]), ("Nock", "Beam", nock), ("MidA", "Beam", mids["A"]), ("MidB", "Beam", mids["B"]), ("MidPull", "Beam", mids["Pull"]), ("Spine", "Nock", (N0 + .15, 0, H))]
    info.update(draw_cm=round((N0 - N1) * 100), spine_cm=round(PT * 100), muzzle=[(N1 + .15 + PT) * 100, 0, H * 100])

# ------------------------------------------------------------------------------------------------ one light mesh, skin
P, F, OF, start = [], [], [], 0
for i, q in enumerate(parts):
    p = L.coords(q.low); t = np.empty(len(q.low.data.loops), np.int32); q.low.data.loops.foreach_get("vertex_index", t); t = t.reshape(-1, 3)
    P.append(p); F.append(t + start); OF.append(np.full(len(t), i)); start += len(p); bpy.data.objects.remove(q.low)
P, F, OF = np.vstack(P).astype(float), np.vstack(F), np.concatenate(OF); OV = np.zeros(len(P), int); OV[F.ravel()] = np.repeat(OF, 3)
o = L.new_object("Low", P, F); me = o.data; assert len(me.polygons) == len(F)
me.uv_layers.new(name="Skin"); L.only(o); bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_mode(type="FACE"); bpy.ops.mesh.select_all(action="SELECT")
bpy.ops.uv.smart_project(angle_limit=1.15, island_margin=0.002, area_weight=0.3); bpy.ops.uv.select_all(action="SELECT"); bpy.ops.uv.average_islands_scale(); bpy.ops.uv.pack_islands(rotate=True, margin_method="ADD", margin=0.0022)
bpy.ops.object.mode_set(mode="OBJECT")
uv = np.empty(len(me.loops) * 2, np.float32); me.uv_layers["Skin"].data.foreach_get("uv", uv); UV0 = uv.reshape(-1, 3, 2); NORMAL = L.normals(o).astype(float)
order = np.empty(len(me.loops), np.int32); me.loops.foreach_get("vertex_index", order); assert (order.reshape(-1, 3) == F).all()
a, b = UV0[:, 1] - UV0[:, 0], UV0[:, 2] - UV0[:, 0]; flat = np.abs(a[:, 0] * b[:, 1] - a[:, 1] * b[:, 0]).sum(); print("UV used %.2f range %.3f..%.3f  %.0f s" % (flat / 2, UV0.min(), UV0.max(), time.time() - T0), flush=True)
bpy.data.objects.remove(o)


def level(name, points, faces, uv0):
    o = L.new_object(name, points, faces); assert len(o.data.polygons) == len(faces), name
    o.data.uv_layers.new(name="Skin", do_init=False).data.foreach_set("uv", uv0.astype(np.float32).ravel()); o.data.uv_layers["Skin"].active_render = True; return o


def bake():
    from PIL import Image
    sc = bpy.context.scene; sc.render.engine = "CYCLES"; sc.cycles.device = "CPU"; sc.cycles.use_denoising = False
    if sc.world is None: sc.world = bpy.data.worlds.new("World")
    sc.world.light_settings.distance = 1.6; s_ = sc.render.bake; s_.use_selected_to_active = True; s_.cage_extrusion = .07; s_.max_ray_distance = .30; s_.margin = 3; s_.margin_type = "EXTEND"; s_.use_clear = False
    got = {n: np.zeros((SIZE, SIZE, 4), np.float32) for n in ("Base Color", "Roughness", "light", "NORMAL", "AO")}; cover = np.zeros((SIZE, SIZE), bool)
    for q in parts: q.high.hide_render = False
    for group in dict.fromkeys(q.group for q in parts):
        mine = [i for i, q in enumerate(parts) if q.group == group]; keep = np.isin(OF, mine); highs = [parts[i].high for i in mine]
        ids = np.unique(F[keep]); new = np.full(len(P), -1); new[ids] = np.arange(len(ids)); low = level("Bake", P[ids], new[F[keep]], UV0[keep]); low.hide_render = True
        t = bpy.data.materials.new("Target"); t.use_nodes = True; low.data.materials.append(t); mats = {m.name: m for h in highs for m in h.data.materials}
        for what, samples in (("Base Color", 6), ("Roughness", 4), ("light", 4), ("NORMAL", 4), ("AO", 40)):
            im = bpy.data.images.new(what, SIZE, SIZE, alpha=True, float_buffer=True); im.colorspace_settings.name = "Non-Color"; im.pixels.foreach_set(np.zeros(SIZE * SIZE * 4, np.float32))
            tex = t.node_tree.nodes.new("ShaderNodeTexImage"); tex.image = im; t.node_tree.nodes.active = tex; sc.cycles.samples = samples; undo = []
            if what not in ("NORMAL", "AO"):
                for m in mats.values():
                    n = m.node_tree; out = next(x for x in n.nodes if x.type == "OUTPUT_MATERIAL"); was = out.inputs["Surface"].links[0].from_socket; e = n.nodes.new("ShaderNodeEmission"); undo.append((n, was, out, e))
                    s = n.nodes["Principled BSDF"].inputs.get(what)
                    if what == "light": v = n.nodes.new("ShaderNodeAttribute"); v.attribute_name = "light"; n.links.new(v.outputs["Color"], e.inputs[0])
                    elif s.links: n.links.new(s.links[0].from_socket, e.inputs[0])
                    else: v = s.default_value; e.inputs[0].default_value = (v, v, v, 1) if isinstance(v, float) else tuple(v)
                    n.links.new(e.outputs[0], out.inputs["Surface"])
            else:
                for m in mats.values():                                                       # the film of the glass is a mix, whose relief a bake does not see
                    n = m.node_tree; out = next(x for x in n.nodes if x.type == "OUTPUT_MATERIAL"); was = out.inputs["Surface"].links[0].from_socket; undo.append((n, was, out, None)); n.links.new(n.nodes["Principled BSDF"].outputs[0], out.inputs["Surface"])
            L.only(low, *highs); low.hide_render = False; bpy.ops.object.bake(type=what if what in ("NORMAL", "AO") else "EMIT"); low.hide_render = True
            d = np.empty(SIZE * SIZE * 4, np.float32); im.pixels.foreach_get(d); d = d.reshape(SIZE, SIZE, 4)[::-1]; hit = d[..., 3] > .5; got[what][hit] = d[hit]
            if what == "Base Color": cover |= hit
            for n, was, out, e in undo:
                n.links.new(was, out.inputs["Surface"])
                if e: n.nodes.remove(e)
            t.node_tree.nodes.remove(tex); bpy.data.images.remove(im); print("BAKED", group, what, "%.3f of the picture, mean" % hit.mean(), d[hit][:, :3].mean(0).round(3), "%.0f s" % (time.time() - T0), flush=True)
        bpy.data.objects.remove(low)
    n = got["NORMAL"]; n[..., 1] = 1 - n[..., 1]; c = np.clip(got["Base Color"][..., :3], 0, 1); c = np.where(c <= .0031308, 12.92 * c, 1.055 * np.maximum(c, 1e-6) ** (1 / 2.4) - .055)
    pictures = dict(D=c, N=n[..., :3], M=np.stack([got["Roughness"][..., 0], got["light"][..., 2], got["AO"][..., 0]], -1), L=got["light"][..., :3])
    # Every empty pixel takes its nearest neighbour, so the small levels of the pictures have no dark seams.
    have, tables = cover.copy(), {key: v.copy() for key, v in pictures.items()}
    for step in range(48):
        if have.all(): break
        for ax, by in ((0, 1), (0, -1), (1, 1), (1, -1)):
            near = np.roll(have, by, ax) & ~have
            for v in tables.values(): v[near] = np.roll(v, by, ax)[near]
            have |= near
    for key, v in tables.items(): Image.fromarray((np.clip(v, 0, 1) * 255 + .5).astype(np.uint8), "RGB").save(os.path.join(OUT, "tex", "T_PD_%s_%s.png" % (NAMES[WHAT], key)))
    print("PICTURES filled", have.mean(), "steps", step, flush=True)


NAMES = dict(body="GlassKiln", bow="HornBow")
if "nobake" not in ARGS: bake()
# The simplification leaves triangles without any size, which the import would drop.
_e = np.linalg.norm(P[F] - P[np.roll(F, 1, 1)], axis=2).min(1); _ok = _e > 1e-5; print("FLAT triangles dropped", int((~_ok).sum()), flush=True); F, UV0, OF = F[_ok], UV0[_ok], OF[_ok]
SKIN_SLOT = bpy.data.materials.new("Kiln")

# ------------------------------------------------------------------------------------------------ detail levels: only corners of the finest one
TREES = {}
for i in range(len(parts)):
    ids = np.flatnonzero(OV == i); t = KDTree(len(ids)); TREES[i] = t
    for v in ids: t.insert(P[v], int(v))
    t.balance()


def coarser(target):
    share = target / len(F); fs, uvs, ofs = [], [], []
    for i, q in enumerate(parts):
        keep = OF == i; ids = np.unique(F[keep]); new = np.full(len(P), -1); new[ids] = np.arange(len(ids)); o = level("Work", P[ids], new[F[keep]], UV0[keep]); L.reduce_to(o, max(16, int(keep.sum() * share))); me = o.data
        f = np.empty(len(me.loops), np.int32); me.loops.foreach_get("vertex_index", f); near = np.array([TREES[i].find(c)[1] for c in L.coords(o)]); u = np.empty(len(me.loops) * 2, np.float32); me.uv_layers[0].data.foreach_get("uv", u)
        f, u = near[f].reshape(-1, 3), u.reshape(-1, 3, 2); ok = (f[:, 0] != f[:, 1]) & (f[:, 1] != f[:, 2]) & (f[:, 2] != f[:, 0]); f, u = f[ok], u[ok]; _, once = np.unique(np.sort(f, 1), axis=0, return_index=True); once.sort()
        fs.append(f[once]); uvs.append(u[once]); ofs.append(np.full(len(once), i)); bpy.data.objects.remove(o)
    return np.vstack(fs), np.vstack(uvs), np.concatenate(ofs)


LEVELS = [(F, UV0, OF) if t is None else coarser(t) for t in TRIS]
if WHAT == "body":
    name = "SM_PD_GlassKiln"; flesh_v = OV == 0; soft = flesh_v * SS(.35, 1.4, P[:, 2]) * SS(1.62, 2.4, np.hypot(P[:, 0], P[:, 1] - .4)); hulls = []
    # The body, the two bulges beside it, the row of sockets and the collar in which the bow turns.
    for keep in ((np.abs(P[:, 0]) < 3.4) & (np.abs(P[:, 1]) < 3.2), (P[:, 0] > 2.6) & (P[:, 1] > -2.6), (P[:, 0] < -2.6) & (P[:, 1] > -2.6), (P[:, 1] < -2.6) & (P[:, 0] < 1.2), (P[:, 1] < -2.6) & (P[:, 0] > -.8)):
        q = P[keep & (P[:, 2] > .25) & (np.hypot(P[:, 0] / 6.6, P[:, 1] / 5.6) < 1) & (OV < 6)]; h = L.hull("UCX_%s_%02d" % (name, len(hulls)), q, 22); h.name = "UCX_%s_%02d" % (name, len(hulls)); hulls.append(h)
    for i, (f, u, of) in enumerate(LEVELS):
        ids = np.unique(f); new = np.full(len(P), -1); new[ids] = np.arange(len(ids)); end = "" if i == 0 else "_LOD%d" % i; o = level(name + end, P[ids], new[f], u)
        L.vertex_uv(o, "Soft", np.stack([soft[ids], np.zeros(len(ids))], 1)); o.data.materials.append(SKIN_SLOT); L.export_fbx(os.path.join(OUT, "fbx", name + end + ".fbx"), [o] + (hulls if i == 0 else [])); bpy.data.objects.remove(o)
    info.update(hulls=len(hulls))
else:
    names = [n for n, _, _ in BONES]; W = np.zeros((len(P), len(names)))
    for i, q in enumerate(parts):
        ids = np.flatnonzero(OV == i)
        for bone, share in q.weights(P[ids]).items(): W[ids, names.index(bone)] = share
    assert abs(W.sum(1) - 1).max() < 1e-4; ue = lambda v: [round(float(v[0]) * 100, 4), round(float(-v[1]) * 100, 4), round(float(v[2]) * 100, 4)]; lods = []
    for f, u, of in LEVELS:
        table, rows, tri = {}, [], []
        for face, corners in zip(f.tolist(), u.tolist()):
            t = []
            for v, c in zip(face, corners):
                key = (v, round(c[0], 5), round(c[1], 5))
                if key not in table: table[key] = len(rows); rows.append((v, c))
                t.append(table[key])
            tri.append(t)
        lods.append(dict(p=[ue(P[v]) for v, _ in rows], n=[[round(float(NORMAL[v][0]), 5), round(float(-NORMAL[v][1]), 5), round(float(NORMAL[v][2]), 5)] for v, _ in rows], uv=[[round(c[0], 6), round(1 - c[1], 6)] for _, c in rows], c=[[1, 1, 1, 1]] * len(rows),
                         w=[[[int(b), round(float(W[v][b]), 5)] for b in np.flatnonzero(W[v] > 1e-4)] for v, _ in rows], t=tri, s=[0] * len(tri)))
    json.dump(dict(name="HornBow", slots=["Bow"], bones=[dict(name=n, parent=q, at=ue(v)) for n, q, v in BONES], sockets=[dict(name="Muzzle", bone="Beam", at=[info["muzzle"][0], 0, info["muzzle"][2]], pitch=0, yaw=0)], lods=lods), open(os.path.join(OUT, "bow.json"), "w"))
    # The spine that flies: its point at the origin, looking along +X.
    i = next(i for i, q in enumerate(parts) if q.name == "Spine"); name = "SM_PD_KilnSpine"
    for j, (f, u, of) in enumerate(LEVELS[:3]):
        f, u = f[of == i], u[of == i]; ids = np.unique(f); new = np.full(len(P), -1); new[ids] = np.arange(len(ids)); end = "" if j == 0 else "_LOD%d" % j
        o = level(name + end, P[ids] - np.array((N0 + .15 + PT, 0, H)), new[f], u); o.data.materials.append(SKIN_SLOT); L.export_fbx(os.path.join(OUT, "fbx", name + end + ".fbx"), [o]); bpy.data.objects.remove(o)
        info.setdefault("spine_levels", []).append(len(f))
info.update(levels=[len(f) for f, _, _ in LEVELS], box=[P.min(0).tolist(), P.max(0).tolist()])
json.dump(info, open(os.path.join(OUT, WHAT + "_info.json"), "w"), indent=1); print("KILN_DONE", WHAT, info, "%.0f s" % (time.time() - T0), flush=True)
