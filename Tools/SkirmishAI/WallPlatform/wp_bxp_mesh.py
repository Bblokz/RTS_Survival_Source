"""Wall weapon platform building meshes (Rus_BXP_WallPlatform_A..E) from the v01 concept designs in wp_concepts.py.

Each mesh is in BXP space = the wall straight's space shifted to its footprint centre: origin (130, -590, 0) of the
Rus_Building_Wall_Soviet straight (SM_RustedRefinery_WalkableWall x 0..260 thick, y -1181..39, top 740.5), +X =
outside, ladder feet at z 0 = the ground. The platform actor attaches to the wall root at (130, -590, 0).

Slots: 0 MI_SovietConcrete, 1 M_ZoneIndustry_Atlas2, 2 M_Nuclear_Tower_Soviet, 3 MI_Emblem_DirectorOfShield,
4 MI_Rus_SandBag_01 (the SandBagPack bags merged in, decimated), 5 MI_TankAmmoCrates (ammo crates).
UCX_ hulls: one per solid concrete primitive (ring parapets per quarter). The wall itself is not in the mesh.
Guns are child actors in the Blueprint: their BXP-space transforms go to <id>.json.

Run:  D:/Blender/BlenderSoftware/5/Blender5.0.exe -b --factory-startup -P wp_bxp_mesh.py -- [A,B,...]
Needs Saved/SkirmishAI/WallPlatform/bags/*.fbx (ue_export_bags.py). Writes Saved/SkirmishAI/WallPlatform/bxp/.
"""
import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import wp_concepts as wc  # noqa: E402

ROOT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishAI/WallPlatform"
BAGS = ROOT + "/bags"
OUT = ROOT + "/bxp"
os.makedirs(OUT, exist_ok=True)
ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
ONLY = set(ARGS[0].split(",")) if ARGS and ARGS[0] else None

ORIGIN = (130.0, -590.0, 0.0)
SLOTS = wc.MAT_NAMES + ["MI_Rus_SandBag_01", "MI_TankAmmoCrates"]
BAG_SLOT, CRATE_SLOT = 4, 5
# decimate ratio per source mesh (the pack is dense: Wall_01 9650 verts)
DECIMATE = {"SM_SandBag_Single_01": 0.45, "SM_SandBag_Single_02": 0.45, "SM_SandBag_Single_03": 0.45,
            "SM_SandBag_Wall_01": 0.22, "SM_SandBag_Wall_02": 0.3, "SM_SandBag_Wall_03": 0.4,
            "SM_TankAmmoCrates_A": 1.0}
BAG_INFO = json.load(open(BAGS + "/bags.json"))


def load_source(name):
    """Imports a UE-exported FBX and returns (mesh data, verts in Blender metres of the UE mesh, mirrored Y)."""
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=BAGS + "/" + name + ".fbx")
    new = [o for o in bpy.data.objects if o not in before and o.type == "MESH"]
    ob = new[0]
    bpy.context.view_layer.objects.active = ob
    for o in bpy.context.scene.objects:
        o.select_set(o == ob)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    ratio = DECIMATE.get(name, 1.0)
    if ratio < 1.0:
        mod = ob.modifiers.new("dec", "DECIMATE")
        mod.ratio = ratio
        bpy.ops.object.modifier_apply(modifier=mod.name)
    me = ob.data
    if me.uv_layers:
        me.uv_layers[0].name = "UVMap"
        while len(me.uv_layers) > 1:
            me.uv_layers.remove(me.uv_layers[-1])
    # check the axis convention against Unreal's bounds (x same, y mirrored, cm -> m)
    xs = [v.co.x for v in me.vertices]
    ys = [v.co.y for v in me.vertices]
    ue = BAG_INFO[name]
    exp = (ue["min"][0] / 100, ue["max"][0] / 100, -ue["max"][1] / 100, -ue["min"][1] / 100)
    got = (min(xs), max(xs), min(ys), max(ys))
    err = max(abs(a - b) for a, b in zip(exp, got))
    print("WP_BXP source %s verts=%d axis_err=%.3f m" % (name, len(me.vertices), err))
    if err > 0.05:
        raise RuntimeError("axis convention mismatch for %s: expected %s got %s" % (name, exp, got))
    for o in new:
        if o != ob:
            bpy.data.objects.remove(o)
    bpy.context.scene.collection.objects.unlink(ob)
    return me


def place(src_me, loc, yaw, scale, slot, name):
    """A copy of src_me at an Unreal-space transform (wall space cm, yaw deg), all faces on `slot`."""
    me = src_me.copy()
    me.materials.clear()
    for mname in SLOTS:  # the full slot list first: Blender clamps material_index to the slots a mesh has
        me.materials.append(bpy.data.materials.get(mname) or bpy.data.materials.new(mname))
    for p in me.polygons:
        p.material_index = slot
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    # UE yaw about +Z (left-handed, Y mirrored) = Blender rotation -yaw
    m = Matrix.Translation(wc.P(loc)) @ Matrix.Rotation(math.radians(-yaw), 4, "Z") @ Matrix.Diagonal((*scale, 1))
    me.transform(m)
    return ob


def main():
    for did, (title, fn) in wc.DESIGNS.items():
        if ONLY and did not in ONLY:
            continue
        wc.reset()
        wc.BM = bmesh.new()
        wc.GROUPS.clear()
        wc._ISL[0] = 0
        wc.RNG.seed(sum(map(ord, did)))
        wc.ORIGIN[:] = ORIGIN
        wc.HULLS = []
        wc.SCENE.clear()
        wc.SCENE.update({"id": did, "title": title, "doc": fn.__doc__.strip(), "bags": [], "bps": [], "statics": [],
                         "walls": []})
        fn()
        name = "SM_RusWallPlatform_" + did
        # main body
        me = bpy.data.meshes.new(name)
        wc.assign_uvs()
        wc.BM.to_mesh(me)
        wc.BM.free()
        body = bpy.data.objects.new(name, me)
        bpy.context.scene.collection.objects.link(body)
        for mname in SLOTS:
            body.data.materials.append(bpy.data.materials.get(mname) or bpy.data.materials.new(mname))
        # bags and crates
        sources = {}
        parts = []
        for i, b in enumerate(wc.SCENE["bags"]):
            src = b["mesh"].split("/")[-1]
            if src not in sources:
                sources[src] = load_source(src)
            parts.append(place(sources[src], b["loc"], b["rot"][1], b.get("scale", [1, 1, 1]), BAG_SLOT, "bag%d" % i))
        for i, s in enumerate(wc.SCENE["statics"]):
            src = s["mesh"].split("/")[-1]
            if src not in sources:
                sources[src] = load_source(src)
            parts.append(place(sources[src], s["loc"], s["rot"][1], s.get("scale", [1, 1, 1]), CRATE_SLOT,
                               "crate%d" % i))
        for o in bpy.context.scene.objects:
            o.select_set(o == body or o in parts)
        bpy.context.view_layer.objects.active = body
        if parts:
            bpy.ops.object.join()
        me = body.data
        bm = bmesh.new()
        bm.from_mesh(me)
        bmesh.ops.triangulate(bm, faces=bm.faces[:], quad_method="BEAUTY", ngon_method="EAR_CLIP")
        bm.to_mesh(me)
        bm.free()
        me.polygons.foreach_set("use_smooth", [False] * len(me.polygons))
        # collision hulls
        hulls = []
        for k, pts in enumerate(wc.HULLS):
            hb = bmesh.new()
            for p in pts:
                hb.verts.new(p)
            bmesh.ops.convex_hull(hb, input=hb.verts[:])
            hme = bpy.data.meshes.new("UCX_%s_%02d" % (name, k))
            hb.to_mesh(hme)
            hb.free()
            hob = bpy.data.objects.new(hme.name, hme)
            bpy.context.scene.collection.objects.link(hob)
            hulls.append(hob)
        # export
        for o in bpy.context.scene.objects:
            o.select_set(o == body or o in hulls)
        path = OUT + "/" + name + ".fbx"
        bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"MESH"}, global_scale=1.0,
                                 apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE", axis_forward="X",
                                 axis_up="Z", mesh_smooth_type="FACE", use_tspace=False, bake_anim=False)
        co = [v.co for v in me.vertices]
        lo = [min(c[a] for c in co) * 100 for a in range(3)]
        hi = [max(c[a] for c in co) * 100 for a in range(3)]
        # Blender -> Unreal: y mirrored
        lo_ue, hi_ue = [lo[0], -hi[1], lo[2]], [hi[0], -lo[1], hi[2]]
        used = sorted({p.material_index for p in me.polygons})
        guns = []
        for g in wc.SCENE["bps"]:
            k = "53k" if "53K" in g["bp"] else ("dshk" if "DShK" in g["bp"] else "mortar")
            loc = [g["loc"][a] - ORIGIN[a] for a in range(3)]
            guns.append({"kind": k, "bp": g["bp"], "loc": [round(v, 1) for v in loc], "yaw": g["rot"][1]})
        info = {"id": did, "title": title, "doc": wc.SCENE["doc"], "mesh": name, "fbx": path,
                "tris": len(me.polygons), "verts": len(me.vertices), "hulls": len(hulls), "slots": SLOTS,
                "slots_used": used, "bounds_lo": [round(v, 1) for v in lo_ue], "bounds_hi": [round(v, 1) for v in hi_ue],
                "guns": guns, "bags": len(wc.SCENE["bags"]), "origin_in_wall_space": list(ORIGIN),
                "ladder_camera": wc.SCENE["cameras"][2]}
        json.dump(info, open(OUT + "/" + name + ".json", "w"), indent=1)
        print("WP_BXP %s tris=%d hulls=%d bags=%d guns=%s lo=%s hi=%s" % (
            name, info["tris"], len(hulls), info["bags"], [g["kind"] for g in guns], info["bounds_lo"],
            info["bounds_hi"]))
        bpy.ops.wm.save_as_mainfile(filepath=OUT + "/" + name + ".blend")


main()
