"""HarvestMetal C: a red Glaskopf ore mound (SM_OreMetal_Glaskopf) cracking open: its own chunks
(SM_OreMetal_Glaskopf_Debris_0/1, SM_OreMetal_Katzengold_Debris_0) break away upward with mint sparks.
Run: blender.exe -b --factory-startup --python designs/mesh/HarvestMetal_C.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import game_mesh as GM
import mesh_scenes as S


def build():
    S.front_key()
    S.placed("Ore", [GM.load("SM_OreMetal_Glaskopf", drop_slots=(1,), mats={0: GM.mat_ore("SM_OreMetal_Glaskopf", "Glaskopf", crust=1.9, crust_tiling=4.0, metal_rough=0.5)})], 2.6, rot=(0, 0, -20))
    for i, (m, loc, rot, sz) in enumerate((("SM_OreMetal_Glaskopf_Debris_0", (0.45, -0.3, 1.75), (30, 60, 10), 0.6),
                                           ("SM_OreMetal_Glaskopf_Debris_1", (0.85, 0.0, 1.35), (80, 20, 40), 0.5),
                                           ("SM_OreMetal_Katzengold_Debris_0", (0.15, -0.5, 2.2), (10, 120, 70), 0.42))):
        S.piece(m, sz, loc, rot, drop=(1,))
    spark = S.glow("Spark", (0.6, 1.0, 0.6), 4.0)
    for k, (x, y, z, r) in enumerate(((0.5, -0.5, 1.4, 0.05), (0.65, -0.6, 1.25, 0.035), (0.3, -0.5, 1.6, 0.03))):
        S.P.sphere("Spark%d" % k, r, (x, y, z), spark).visible_shadow = False
    meshes = [o for o in L.COLL.objects if o.type == 'MESH']
    return S.frame(meshes, az=-28, el=24, lens=60)


L.run("HarvestMetal_C", build, rim=GM.RIM["green"])
