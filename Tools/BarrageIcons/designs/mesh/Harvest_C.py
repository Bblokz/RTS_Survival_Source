"""Harvest C: one big game radixite crystal (SM_Crystal1, MI_Crystal1 textures) being cut: chunks (SM_Crystal1_Debris_0..2) break away up and to the right with small mint sparks. Run: blender.exe -b --factory-startup --python designs/mesh/Harvest_C.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import game_mesh as GM
import mesh_scenes as S


def build():
    S.front_key()
    core = S.placed("Core", [GM.load("SM_Crystal1")], 2.5, rot=(0, 0, -55))
    import bpy
    from mathutils import Vector
    bpy.context.view_layer.update()
    cm = S.objs_of(core)[0]
    tip = max((cm.matrix_world @ v.co for v in cm.data.vertices), key=lambda p: p.z)
    # chunks break off just above and right of the crystal's tip (offsets in metres from the tip)
    for i, (m, off, rot, sz) in enumerate((("SM_Crystal1_Debris_1", (0.45, -0.1, 0.25), (30, 60, 10), 0.6),
                                           ("SM_Crystal1_Debris_2", (0.85, 0.1, -0.15), (80, 20, 40), 0.5),
                                           ("SM_Crystal1_Debris_0", (0.3, -0.2, 0.75), (10, 120, 70), 0.42))):
        S.piece(m, sz, tuple(tip + Vector(off)), rot)
    spark = S.glow("Spark", (0.6, 1.0, 0.6), 4.0)
    for k, (x, y, z, r) in enumerate(((0.12, -0.3, -0.05, 0.05), (0.3, -0.35, -0.2, 0.035), (0.05, -0.3, 0.2, 0.03),
                                      (0.45, -0.3, 0.05, 0.03))):
        S.P.sphere("Spark%d" % k, r, tuple(tip + Vector((x, y, z))), spark).visible_shadow = False
    meshes = [o for o in L.COLL.objects if o.type == 'MESH']
    return S.frame(meshes, az=-28, el=22, lens=60)


L.run("Harvest_C", build, rim=GM.RIM["green"])
