"""Writes all meshes as FBX with levels of detail to V:/RR_Velbert/blender/decoy/fbx and meshes.json (what goes where, collision, anchors for `living`).
blender -b --factory-startup --python export.py -- [name part ...]"""
import json
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, "V:/RR_Velbert/terrain")
import bmesh  # noqa: E402
import bpy  # noqa: E402
import decoy_kit as D  # noqa: E402
import lie_kit as LK  # noqa: E402
import preview as P  # noqa: E402
import winding  # noqa: E402

OUT = "V:/RR_Velbert/blender/decoy/fbx/"


def meshes():
    for lie in (1, 2, 3):
        for n in (1, 2, 3, 4):
            for state in ("Plot", "Stand", "Burnt"):
                d = D.dummy(lie, n)
                yield "Dummy_%d%d_%s" % (lie, n, state), (lambda d=d, state=state: d.build(state)), None
        for name, (k, at) in LK.parts(lie).items():
            yield name, (lambda k=k: k), at
    for i in range(3):
        yield "Wagon_%d" % i, (lambda i=i: LK.wagon(i, 50 + i)), None
    pole, swing, hook = LK.opening_lamp()
    yield "OpeningLamp", lambda: pole, None
    yield "OpeningLamp_Swing", lambda: swing, hook


def prism(ring, z0, z1):
    return [(x, y, z) for z in (z0, z1) for x, y in ring]


def hulls(name):
    """Simple collision: point clouds in the stage frame, each one a convex hull. Without the guy ropes, so shells only stop at cloth."""
    if name.startswith("Chimney_"):
        H = 22.0 if name[8] != "3" else 17.6
        return [prism([(.75 * math.cos(i * math.pi / 4), .75 * math.sin(i * math.pi / 4)) for i in range(8)], 0, H)]
    if not name.endswith("_Stand"):
        return []
    d = D.dummy(int(name[6]), int(name[7]))
    d.setup()
    W, S = d.W / 2 + .2, d.D / 2 + .2
    if isinstance(d, D.Gasometer):
        ring = lambda r: [(r * math.cos(i * math.pi / 6), r * math.sin(i * math.pi / 6)) for i in range(12)]  # noqa: E731
        return [prism(ring(d.r + .15), 0, d.h) + prism(ring(.5), d.h, d.h + d.dome)]
    if isinstance(d, D.Saw):
        out = [prism([(-W, -S), (W, -S), (W, S), (-W, S)], 0, d.H)]
        for j in range(d.teeth):
            y0 = -d.D / 2 + j * d.pitch
            out.append([(x, y, z) for x in (-W, W) for y, z in ((y0, d.H), (y0, d.H + d.RISE), (y0 + d.pitch, d.H))])
        return out
    a, b = (-W, W) if isinstance(d, D.Rolling) else (d.ha - .2, d.hb + .2)
    ys = [-S, -S * .5, 0, d.y0 if isinstance(d, D.Rolling) else .8, S * .5, S]
    out = [[(x, y, z) for x in (a, b) for y in ys for z in (0, d.z(max(-d.D / 2, min(d.D / 2, y))))]]
    if isinstance(d, D.Rolling):
        out.append([(x, y, z) for x in (a + .5, b - .5) for y in (d.y0 - d.LY, d.y0 + d.LY) for z in (d.H + d.RISE - .4, d.H + d.RISE + d.LH)])
    return out


def add_hulls(name):
    out = []
    for i, pts in enumerate(hulls(name)):
        me = bpy.data.meshes.new("hull")
        bm = bmesh.new()
        for x, y, z in pts:
            bm.verts.new((y, -x, z))                                             # stage -> Blender, as preview.mesh
        res = bmesh.ops.convex_hull(bm, input=bm.verts)
        bmesh.ops.delete(bm, geom=list({v for v in res["geom_interior"] + res["geom_unused"] if isinstance(v, bmesh.types.BMVert)}), context="VERTS")
        bm.to_mesh(me)
        bm.free()
        o = bpy.data.objects.new("UCX_SM_VEL_%s_%02d" % (name, i), me)
        bpy.context.scene.collection.objects.link(o)
        out.append(o)
    return out


def level(o, ratio):
    m = o.modifiers.new("d", "DECIMATE")
    m.ratio, m.use_collapse_triangulate = ratio, True


def export(name, k):
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    if name.endswith("_Burnt"):                                                  # fourth vertex colour 0 = ash and rust may lie on it (shaders.LOOK)
        corners = [P.K.SLOTS[s] for f, s in zip(k.f, k.slot) for _ in f]
        k.col = [c if s in ("Char", "Ground") else (*c[:3], 0.0) for c, s in zip(k.col, corners)]
    wrong = winding.faults(k)[0]
    if wrong:
        raise SystemExit("REFUSED %s: %d parts with wrong winding, first %s" % (name, len(wrong), wrong[0]))
    base = P.mesh(k, "SM_VEL_" + name)
    tris = k.triangles()
    ratios = [1.0] + ([.45, .16] if tris > 5000 else [.4] if tris > 1500 else [])
    if name.startswith("Ground"):
        ratios = [1.0]
    objs = []
    for i, q in enumerate(ratios):
        o = base if i == 0 else base.copy()
        if i:
            o.data = base.data.copy()
            o.name = "%s_LOD%d" % (base.name, i)
            bpy.context.scene.collection.objects.link(o)
            level(o, q)
        t = o.modifiers.new("t", "TRIANGULATE")
        t.keep_custom_normals = True
        objs.append(o)
    bpy.context.scene.unit_settings.scale_length = 1.0
    files, ucx = [], add_hulls(name)
    for i, o in enumerate(objs):                                                 # one file per level: the importer sets the levels itself
        bpy.ops.object.select_all(action="DESELECT")
        o.select_set(True)
        for u in ucx if i == 0 else []:
            u.select_set(True)
        bpy.context.view_layer.objects.active = o
        f = OUT + "SM_VEL_%s%s.fbx" % (name, "" if i == 0 else "_LOD%d" % i)
        bpy.ops.export_scene.fbx(filepath=f, use_selection=True, object_types={"MESH"}, apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE", axis_forward="X", axis_up="Z",
                                 mesh_smooth_type="FACE", use_mesh_modifiers=True, use_tspace=False, bake_anim=False, add_leaf_bones=False, colors_type="LINEAR", prioritize_active_color=True)
        files.append(f)
    b = [[min(p[i] for p in k.v) for i in range(3)], [max(p[i] for p in k.v) for i in range(3)]]
    return {"files": files, "tris": tris, "hulls": len(ucx), "slots": [P.K.SLOTS[s] for s in sorted(set(k.slot))], "box_enu_m": [[float(round(q, 2)) for q in p] for p in b]}


if __name__ == "__main__":
    want = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    os.makedirs(OUT, exist_ok=True)
    path = OUT + "meshes.json"
    info = json.load(open(path)) if want and os.path.exists(path) else {}
    for name, make, at in meshes():
        if want and not any(w in name for w in want):
            continue
        info[name] = export(name, make())
        if at is not None:
            info[name]["at_enu_m"] = [float(round(q, 3)) for q in at]
    json.dump(info, open(path, "w"), indent=1)
    print("EXPORTED", len(info), "meshes", sum(i["tris"] for i in info.values()), "tris")
