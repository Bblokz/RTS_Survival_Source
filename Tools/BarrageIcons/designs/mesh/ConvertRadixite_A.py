"""ConvertRadixite A: the game's radixite core (SM_RadixiteCore_1) behind on the left, the scavenge vehicle-parts pile
(SM_ScavObj_VehicleParts1, its atlas textures) in front on the right, a glowing mint arc arrow from crystal to parts.
Run: blender.exe -b --factory-startup --python designs/mesh/ConvertRadixite_A.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import game_mesh as GM
import mesh_scenes as S


def build():
    S.front_key()
    c = S.placed("Core", [GM.load("SM_RadixiteCore_1")], 1.9, loc=(-1.0, 0.7, 0), rot=(0, 0, 10))
    p = S.placed("Parts", [GM.load("SM_ScavObj_VehicleParts1")], 2.4, loc=(0.75, -0.55, 0), rot=(0, 0, 25))
    a = S.arrow_curved("Arc", 1.05, 0.28, 160, 28, 0.5, 0.75, S.accent("green"), depth=0.14, loc=(-0.1, 0.0, 1.55),
                       rot=(90, 0, -25))
    return S.frame(S.objs_of(c) + S.objs_of(p) + [a], az=-25, el=28, lens=60)


L.run("ConvertRadixite_A", build, rim=GM.RIM["green"])
