"""Production mesh for the raised German Pak 40 pit (owner's pick 2026-12-15: concept C1 "Betonsockel_Fuesse").

The game's Pak pit (SM_GerPit_Pak, source GerDefenses/Exports/SM_GerPit_Pak_Opt.fbx) is lifted onto a battered
concrete drum (deck at DECK_Z) braced by five radial concrete slab feet on footing pads, with an ammunition room door,
a steel railing round the rim and a caged steel ladder at the back (-X, the pit's crew entrance). The pit's buried
skirt bags are dropped (they would hang inside the drum); the drum, feet and pads go down to -60 instead, like every
German field defense, so the mesh sits on uneven ground. The pit part is decimated to ~45 % here (the old asset used
LOD0 percent_triangles 0.4 on the same source), so the Unreal asset runs plain LargeProp LODs.

Slots (same order as the old asset, the capture object overrides by index; steel appended):
  0 GerPit_Atlas    M_GerCamoConcretePalet_Atlas (pit planks/fabric + drum concrete, door recess mud)
  1 GerPit_Ammo     M_Ger_AmmoBox
  2 GerPit_Sandbag  M_GerSandBagScaffold_Atlas
  3 GerPit_Steel    M_TrenchPosition_Steel (ladder, railing, door)
UCX_ hulls: drum, five feet + pads, ladder, 16 boxes round the pit's sandbag ring. No sockets (no trench port).

Run: D:/Blender/BlenderSoftware/5/Blender5.0.exe -b --factory-startup -P pr_production.py
Writes Saved/GerPakRaised/production/SM_GerPit_Pak.fbx (+ a preview .blend).
"""
import math
import os
import sys

import bmesh
import bpy
from mathutils import Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pr_concepts as pc  # noqa: E402

PIT_FBX = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/GerDefenses/Exports/SM_GerPit_Pak_Opt.fbx"
OUT = "D:/UE5Projects/RTS_Survival/Saved/GerPakRaised/production"
NAME = "SM_GerPit_Pak"
DECK_Z = 280.0          # cm, pit deck (old z 0) on top of the drum
DRUM_R_FOOT, DRUM_R_TOP = 650.0, 590.0
COPING_R = 600.0
BURY = -60.0
FOOT_ANGLES = (0.0, 72.0, 144.0, 216.0, 288.0)   # 144 / 216 flank the ladder at the back
FOOT_REACH = 230.0
PIT_DECIMATE = 0.45
LADDER_X = -668.0
SLOTS = ["GerPit_Atlas", "GerPit_Ammo", "GerPit_Sandbag", "GerPit_Steel"]


def slab_foot(ang_deg, r_in, reach, z_top, thick=45.0):
    a = math.radians(ang_deg)
    u = (math.cos(a), math.sin(a))
    n = (-u[1] * thick / 2, u[0] * thick / 2)
    prof = [(r_in - 40, BURY), (r_in + reach, BURY), (r_in + reach, 60), (r_in - 40, z_top)]
    tmp = bmesh.new()
    side = []
    for s in (-1, 1):
        side.append([tmp.verts.new(pc.P((u[0] * r + n[0] * s, u[1] * r + n[1] * s, z))) for r, z in prof])
    tmp.faces.new(side[0][::-1])
    tmp.faces.new(side[1])
    for i in range(4):
        j = (i + 1) % 4
        tmp.faces.new((side[0][i], side[0][j], side[1][j], side[1][i]))
    pc.commit(tmp, "conc")
    return foot_pad(u, r_in, reach, thick)


def foot_pad(u, r_in, reach, thick):
    c0 = r_in + reach * 0.5
    w, l = thick + 110, reach + 40
    pts = []
    for du, dn in ((-l / 2, -w / 2), (l / 2, -w / 2), (l / 2, w / 2), (-l / 2, w / 2)):
        pts.append((u[0] * (c0 + du) - u[1] * dn, u[1] * (c0 + du) + u[0] * dn))
    pc.poly(pts, BURY, 22, "conc")
    return pts


def door_box(ang_deg, r0, r1, w, z0, z1, reg):
    a = math.radians(ang_deg)
    u = (math.cos(a), math.sin(a))
    t = (-u[1], u[0])
    pc.poly([(u[0] * r0 - t[0] * w, u[1] * r0 - t[1] * w), (u[0] * r1 - t[0] * w, u[1] * r1 - t[1] * w),
             (u[0] * r1 + t[0] * w, u[1] * r1 + t[1] * w), (u[0] * r0 + t[0] * w, u[1] * r0 + t[1] * w)],
            z0, z1, reg)


def build_structure():
    h = DECK_Z
    n = 24
    pc.frustum_ring((0, 0), DRUM_R_FOOT, DRUM_R_TOP, BURY, h, n, "conc", cap="conc")
    # Top 3 cm under the pit floor (old z 5 -> 285): a coping above it covered the floor.
    pc.prism((0, 0), COPING_R, COPING_R, h - 25, h + 2, n, "conc", rot=math.pi / n)
    pads = [slab_foot(a, 630, FOOT_REACH, h - 70) for a in FOOT_ANGLES]
    door_box(108, 600, 650, 90, 0, 200, "mud")
    door_box(108, 645, 655, 80, 5, 195, "steel")
    door_box(108, 630, 668, 110, 195, 225, "conc")
    pc.ladder(LADDER_X, 0, 0, h, -625, side=-1, cage=True, foot=True, brace_every=95, width=55)
    pts = [(615 * math.cos(math.radians(d)), 615 * math.sin(math.radians(d))) for d in range(-165, 166, 15)]
    pc.rail(pts, h, h=100, reg="steel", post_every=170)
    return pads


# ---------------------------------------------------------------- collision hulls (UCX_)
UCX = []


def ucx_points(points_cm):
    UCX.append([pc.P(p) for p in points_cm])


def ucx_prism(outline, z0, z1):
    ucx_points([(x, y, z0) for x, y in outline] + [(x, y, z1) for x, y in outline])


def build_collision(pads):
    n = 16
    foot = pc.ngon((0, 0), DRUM_R_FOOT, n, rot=0.0)
    top = pc.ngon((0, 0), COPING_R, n, rot=0.0)
    ucx_points([(x, y, BURY) for x, y in foot] + [(x, y, DECK_Z + 6) for x, y in top])
    for ang, pad in zip(FOOT_ANGLES, pads):
        a = math.radians(ang)
        u = (math.cos(a), math.sin(a))
        nn = (-u[1] * 22.5, u[0] * 22.5)
        pts = []
        for r, z in ((610, BURY), (630 + FOOT_REACH, BURY), (630 + FOOT_REACH, 60), (610, DECK_Z - 70)):
            for s in (-1, 1):
                pts.append((u[0] * r + nn[0] * s, u[1] * r + nn[1] * s, z))
        ucx_points(pts)
        ucx_prism(pad, BURY, 22)
    ucx_prism([(LADDER_X - 80, -45), (LADDER_X + 20, -45), (LADDER_X + 20, 45), (LADDER_X - 80, 45)], 0, DECK_Z + 110)
    # the pit's sandbag ring (inner r ~400, three courses to ~82 cm above the deck), crew entrance at the back open
    for i in range(n):
        a0, a1 = 360.0 * i / n, 360.0 * (i + 1) / n
        mid = (a0 + a1) / 2
        if abs((mid - 180 + 180) % 360 - 180) < 20:
            continue
        q = []
        for rr, aa in ((400, a0), (400, a1), (485, a1), (485, a0)):
            t = math.radians(aa)
            q.append((rr * math.cos(t), rr * math.sin(t)))
        ucx_prism(q, DECK_Z, DECK_Z + 82)


# ---------------------------------------------------------------- assemble
def pit_object():
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=PIT_FBX)
    obj = [o for o in bpy.data.objects if o not in before and o.type == "MESH"][0]
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bm = bmesh.from_edit_mesh(obj.data) if False else bmesh.new()
    bm.from_mesh(obj.data)
    buried = [f for f in bm.faces if max(v.co.z for v in f.verts) < -0.02]
    bmesh.ops.delete(bm, geom=buried, context="FACES")
    loose = [v for v in bm.verts if not v.link_faces]
    bmesh.ops.delete(bm, geom=loose, context="VERTS")
    for v in bm.verts:
        v.co.z += DECK_Z / 100.0
    bm.to_mesh(obj.data)
    bm.free()
    print("PR_PROD pit faces after skirt drop", len(obj.data.polygons), "dropped", len(buried))
    mod = obj.modifiers.new("dec", "DECIMATE")
    mod.ratio = PIT_DECIMATE
    mod.use_collapse_triangulate = True
    bpy.ops.object.modifier_apply(modifier="dec")
    print("PR_PROD pit faces decimated", len(obj.data.polygons))
    return obj


def structure_object():
    pc.BM = bmesh.new()
    pc.GROUPS.clear()
    pc._ISL[0] = 0
    pads = build_structure()
    me = bpy.data.meshes.new("structure")
    pc.assign_uvs()
    bmesh.ops.triangulate(pc.BM, faces=pc.BM.faces[:], quad_method="BEAUTY", ngon_method="EAR_CLIP")
    pc.BM.to_mesh(me)
    pc.BM.free()
    # concept slots: 0 atlas, 1 bank, 2 steel, 3 glow -> production slots 0 atlas, 3 steel
    remap = {pc.ATLAS: 0, pc.STEEL: 3}
    idx = [remap[p.material_index] for p in me.polygons]
    ob = bpy.data.objects.new("structure", me)
    bpy.context.scene.collection.objects.link(ob)
    return ob, idx, pads


def main():
    pc.reset()
    os.makedirs(OUT, exist_ok=True)
    mats = [bpy.data.materials.new(s) for s in SLOTS]
    pit = pit_object()
    pit_idx = [{"GerPit_Atlas": 0, "GerPit_Ammo": 1, "GerPit_Sandbag": 2}[pit.data.materials[p.material_index].name.split(".")[0]]
               for p in pit.data.polygons]
    st, st_idx, pads = structure_object()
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
    build_collision(pads)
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
    print("PR_PROD faces=%d z=%.2f..%.2f hulls=%d" % (len(pit.data.polygons), min(zs), max(zs), len(hulls)))
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, NAME + ".fbx"), use_selection=True, object_types={"MESH"},
                             global_scale=1.0, apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE",
                             axis_forward="X", axis_up="Z", mesh_smooth_type="FACE", use_tspace=False,
                             bake_anim=False)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, NAME + "_preview.blend"))
    print("PR_PROD exported", os.path.join(OUT, NAME + ".fbx"))


main()
