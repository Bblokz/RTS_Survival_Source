"""ConvertRadixite B: the game's vehicle-parts pile (SM_ScavObj_VehicleParts4) as hero, radixite chunks
(SM_RadixiteCore_1_Debris_0/1, SM_Crystal1_Debris_0/1) raining into it from above past a glowing mint down arrow.
Run: blender.exe -b --factory-startup --python designs/mesh/ConvertRadixite_B.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import game_mesh as GM
import mesh_scenes as S


def build():
    S.front_key()
    p = S.placed("Parts", [GM.load("SM_ScavObj_VehicleParts4")], 3.2, rot=(0, 0, -20))
    for i, (m, loc, rot, sz) in enumerate((("SM_RadixiteCore_1_Debris_1", (-0.3, 0.0, 1.35), (30, 60, 10), 1.1),
                                           ("SM_Crystal1_Debris_1", (0.4, -0.2, 1.8), (80, 20, 40), 0.95),
                                           ("SM_Crystal1_Debris_0", (0.05, 0.2, 2.35), (60, 10, 20), 0.8))):
        S.piece(m, sz, loc, rot)
    S.arrow_straight("Arrow", 0.8, 0.3, 0.42, 0.78, S.accent("green"), depth=0.14, loc=(0.0, 0.0, 3.15),
                     rot=(0, 90, -120))
    meshes = [o for o in L.COLL.objects if o.type == 'MESH']
    return S.frame(meshes, az=-30, el=16, lens=60)


L.run("ConvertRadixite_B", build, rim=GM.RIM["green"])
