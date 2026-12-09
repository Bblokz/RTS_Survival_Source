"""ConvertRadixite C: high view: a radixite crystal (SM_Crystals1, MI_Crystals1) at the upper left, the vehicle-parts
pile (SM_SavObj_VehicleParts3) large at the lower right, a glowing mint arrow on the ground from one to the other.
Run: blender.exe -b --factory-startup --python designs/mesh/ConvertRadixite_C.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import game_mesh as GM
import mesh_scenes as S


def build():
    S.front_key()
    c = S.placed("Crystal", [GM.load("SM_Crystals1")], 2.6, loc=(-0.45, 1.35, 0), rot=(0, 0, -30))
    p = S.placed("Parts", [GM.load("SM_SavObj_VehicleParts3")], 2.5, loc=(0.75, -0.75, 0), rot=(0, 0, 10))
    a = S.arrow_straight("Arrow", 1.25, 0.32, 0.5, 0.8, S.accent("green"), depth=0.12, loc=(0.15, 0.25, 0.1),
                         rot=(0, 0, -59))
    return S.frame(S.objs_of(c) + S.objs_of(p) + [a], az=-15, el=62, lens=55)


L.run("ConvertRadixite_C", build, rim=GM.RIM["green"])
