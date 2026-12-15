"""Production mesh for the raised German Flak 37 pit (owner's pick 2026-12-15: concept FL_D "Kasemattensockel_Einschnitt").

The live SM_GerPit_Flak (LOD0 exported by fr_export_pit.py, already reduced) is lifted 1 m onto a square German concrete
plinth with chamfered corners and steel ammunition hatches in both flanks. The field trench runs into a concrete-lined
cut in the rear face; a short concrete stair at the inner end climbs to the deck. TrenchPort_Rear moves from
(-558, 0, 0) to the plinth face (-645, 0, 0), still at ground level, so the field trench kit and the pit's trench neck
join as before (the socket is added in Unreal by fr_import.py). The pit's buried skirt bags are dropped; the plinth goes
down to BURY instead.

Slots (same order as the old asset, the capture object overrides by index; steel appended):
  0 GerPit_Atlas    M_GerCamoConcretePalet_Atlas (pit + plinth concrete)
  1 GerPit_Ammo     M_Ger_AmmoBox
  2 GerPit_Sandbag  M_GerSandBagScaffold_Atlas
  3 GerPit_Steel    M_TrenchPosition_Steel (hatches, rails)
UCX_ hulls: plinth block, two cheeks, stair steps, boxes round the pit's sandbag ring (rear entrance open).

Run: D:/Blender/BlenderSoftware/5/Blender5.0.exe -b --factory-startup -P fr_production.py
Writes Saved/GerFlakRaised/production/SM_GerPit_Flak.fbx (+ a preview .blend).
"""
import collections
import math
import os
import sys

import bmesh
import bpy

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "GerPakRaised"))
import pr_concepts as pc  # noqa: E402

PIT_FBX = "D:/UE5Projects/RTS_Survival/Saved/GerFlakRaised/source/SM_GerPit_Flak_live.fbx"
OUT = "D:/UE5Projects/RTS_Survival/Saved/GerFlakRaised/production"
NAME = "SM_GerPit_Flak"
DECK_Z = 100.0          # cm, the pit (old z 0) on 1 m of concrete
TOP_GAP = 3.0           # plinth top this far under the pit floor; measured below
BURY = -60.0
HW = 645.0              # plinth half width; the rear face is the trench port
CHAMFER = 140.0
SLOT = 115.0            # half width of the rear cut
X_CUT = -HW + 260.0     # inner end of the cut
STAIR_RUN = 180.0
STEP_RISE = 20.0
PORT_X = -HW
SLOTS = ["GerPit_Atlas", "GerPit_Ammo", "GerPit_Sandbag", "GerPit_Steel"]
MAT_TO_SLOT = {"M_GerCamoConcretePalet_Atlas": 0, "M_Ger_AmmoBox": 1, "M_GerSandBagScaffold_Atlas": 2,
               "GerPit_Atlas": 0, "GerPit_Ammo": 1, "GerPit_Sandbag": 2}
STATE = {"top": DECK_Z - TOP_GAP}
STEPS = []


def cheek_outlines():
    """The two blocks either side of the cut, chamfered on their outer rear corner."""
    right = [(-HW, -HW + CHAMFER), (-HW + CHAMFER, -HW), (X_CUT + 1, -HW), (X_CUT + 1, -SLOT), (-HW, -SLOT)]
    left = [(-HW, SLOT), (X_CUT + 1, SLOT), (X_CUT + 1, HW), (-HW + CHAMFER, HW), (-HW, HW - CHAMFER)]
    return right, left


def build_structure():
    top = STATE["top"]
    # chamfer only the front corners of the main block: its rear corners meet the cheeks
    main = [(X_CUT, -HW), (HW - CHAMFER, -HW), (HW, -HW + CHAMFER), (HW, HW - CHAMFER), (HW - CHAMFER, HW), (X_CUT, HW)]
    pc.poly(main, BURY, top, "conc")
    with pc.island():
        for outline in cheek_outlines():
            pc.poly(outline, BURY, top, "conc")
    # the cut's floor: a thin concrete slab at ground level, the stair at its inner end
    pc.box((-HW, -SLOT, BURY), (X_CUT - STAIR_RUN, SLOT, 2), "conc")
    n = max(2, int(round(top / STEP_RISE)))
    run = STAIR_RUN / (n - 1)
    with pc.island():
        for i in range(n - 1):
            x0 = X_CUT - run * (i + 1)
            z1 = top - STEP_RISE * (i + 1)
            pc.box((x0, -SLOT + 5, BURY), (X_CUT, SLOT - 5, z1), "conc")
            STEPS.append((x0, z1))
    # steel ammunition hatches in both flanks, steel rails along the cut
    with pc.island():
        for y in (-HW - 3, HW + 3):
            for x in (-150, 170):
                pc.box((x - 55, y - 3, 8), (x + 55, y + 3, 82), "steel")
    for y in (-SLOT - 12, SLOT + 12):
        pc.rail([(X_CUT, y), (-HW + 10, y)], top, h=95, reg="steel", post_every=120)


# ---------------------------------------------------------------- collision hulls (UCX_)
UCX = []


def ucx_points(points_cm):
    UCX.append([pc.P(p) for p in points_cm])


def ucx_prism(outline, z0, z1):
    ucx_points([(x, y, z0) for x, y in outline] + [(x, y, z1) for x, y in outline])


def build_collision():
    top = DECK_Z
    ucx_prism([(X_CUT, -HW), (HW - CHAMFER, -HW), (HW, -HW + CHAMFER), (HW, HW - CHAMFER), (HW - CHAMFER, HW),
               (X_CUT, HW)], BURY, top)
    for outline in cheek_outlines():
        ucx_prism(outline, BURY, top)
    for x0, z1 in STEPS:
        ucx_prism([(x0, -SLOT), (X_CUT, -SLOT), (X_CUT, SLOT), (x0, SLOT)], BURY, z1)
    # the pit's sandbag ring (inner r ~430, four courses to ~105 cm above the deck), crew entrance at the back open
    n = 16
    for i in range(n):
        a0, a1 = 360.0 * i / n, 360.0 * (i + 1) / n
        if abs(((a0 + a1) / 2 - 180 + 180) % 360 - 180) < 20:
            continue
        q = []
        for rr, aa in ((430, a0), (430, a1), (520, a1), (520, a0)):
            t = math.radians(aa)
            q.append((rr * math.cos(t), rr * math.sin(t)))
        ucx_prism(q, top, top + 105)


# ---------------------------------------------------------------- assemble
def pit_object():
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=PIT_FBX)
    new = [o for o in bpy.data.objects if o not in before and o.type == "MESH"]
    obj = new[0]
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    me = obj.data
    floor = collections.Counter()
    for f in me.polygons:
        c = f.center
        if (c.x ** 2 + c.y ** 2) ** 0.5 < 3.5 and f.normal.z > 0.9:
            floor[round(c.z * 100)] += 1
    floor_z = floor.most_common(1)[0][0] if floor else 0
    print("FR_PROD pit floor z (cm, most faces) %s, top counts %s" % (floor_z, floor.most_common(4)))
    STATE["top"] = DECK_Z + min(0, floor_z) - TOP_GAP
    bm = bmesh.new()
    bm.from_mesh(me)
    buried = [f for f in bm.faces if max(v.co.z for v in f.verts) < -0.02]
    bmesh.ops.delete(bm, geom=buried, context="FACES")
    loose = [v for v in bm.verts if not v.link_faces]
    bmesh.ops.delete(bm, geom=loose, context="VERTS")
    for v in bm.verts:
        v.co.z += DECK_Z / 100.0
    bm.to_mesh(me)
    bm.free()
    print("FR_PROD pit faces after skirt drop", len(me.polygons), "dropped", len(buried), "mats",
          [m.name for m in me.materials])
    return obj


def structure_object():
    pc.BM = bmesh.new()
    pc.GROUPS.clear()
    pc._ISL[0] = 0
    build_structure()
    me = bpy.data.meshes.new("structure")
    pc.assign_uvs()
    bmesh.ops.triangulate(pc.BM, faces=pc.BM.faces[:], quad_method="BEAUTY", ngon_method="EAR_CLIP")
    pc.BM.to_mesh(me)
    pc.BM.free()
    remap = {pc.ATLAS: 0, pc.STEEL: 3}
    idx = [remap[p.material_index] for p in me.polygons]
    ob = bpy.data.objects.new("structure", me)
    bpy.context.scene.collection.objects.link(ob)
    return ob, idx


def main():
    pc.reset()
    os.makedirs(OUT, exist_ok=True)
    mats = [bpy.data.materials.new(s) for s in SLOTS]
    pit = pit_object()
    pit_idx = [MAT_TO_SLOT[pit.data.materials[p.material_index].name.split(".")[0]] for p in pit.data.polygons]
    st, st_idx = structure_object()
    st.data.polygons.foreach_set("use_smooth", [False] * len(st.data.polygons))
    for ob, idx in ((pit, pit_idx), (st, st_idx)):
        ob.data.materials.clear()
        for m in mats:
            ob.data.materials.append(m)
        ob.data.polygons.foreach_set("material_index", idx)
    bpy.ops.object.select_all(action="DESELECT")
    pit.select_set(True)
    st.select_set(True)
    bpy.context.view_layer.objects.active = pit
    bpy.ops.object.join()
    pit.name = pit.data.name = NAME
    used = sorted({p.material_index for p in pit.data.polygons})
    assert used == [0, 1, 2, 3], used
    build_collision()
    hulls = []
    for i, pts in enumerate(UCX):
        me = bpy.data.meshes.new("UCX_%s_%02d" % (NAME, i))
        bm = bmesh.new()
        for p in pts:
            bm.verts.new(p)
        bmesh.ops.convex_hull(bm, input=bm.verts[:])
        bm.to_mesh(me)
        bm.free()
        ob = bpy.data.objects.new(me.name, me)
        bpy.context.scene.collection.objects.link(ob)
        hulls.append(ob)
    bpy.ops.object.select_all(action="DESELECT")
    for o in [pit] + hulls:
        o.select_set(True)
    bpy.context.view_layer.objects.active = pit
    zs = [v.co.z for v in pit.data.vertices]
    xs = [v.co.x for v in pit.data.vertices]
    print("FR_PROD faces=%d verts=%d x=%.2f..%.2f z=%.2f..%.2f hulls=%d plinth_top=%.1f" % (
        len(pit.data.polygons), len(pit.data.vertices), min(xs), max(xs), min(zs), max(zs), len(hulls), STATE["top"]))
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, NAME + ".fbx"), use_selection=True, object_types={"MESH"},
                             global_scale=1.0, apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE",
                             axis_forward="X", axis_up="Z", mesh_smooth_type="FACE", use_tspace=False,
                             bake_anim=False)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, NAME + "_preview.blend"))
    print("FR_PROD exported", os.path.join(OUT, NAME + ".fbx"))


main()
