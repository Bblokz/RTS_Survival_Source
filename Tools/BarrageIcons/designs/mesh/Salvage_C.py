"""Salvage C: the game's destroyed Tiger I seen high from the rear left, parts (SM_ScavObj_VehicleParts3 pieces) being
lifted out of its burnt engine deck along an emissive orange up arrow.
Run: blender.exe -b --factory-startup --python designs/mesh/Salvage_C.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import game_mesh as GM
import mesh_scenes as S


def build():
    S.front_key()
    objs = S.tiger_wreck()
    p = S.placed("Parts", [GM.load("SM_SavObj_VehicleParts3")], 2.2, loc=(-1.6, 0.0, 2.7), rot=(15, -10, 30), ground=False)
    a = S.arrow_straight("Up", 1.9, 0.5, 0.8, 1.3, S.accent("blue"), depth=0.18, loc=(-1.6, 0.0, 4.6), rot=(0, -90, -60))
    return S.frame(objs + S.objs_of(p) + [a], az=-110, el=34, lens=55)


L.run("Salvage_C", build, rim=GM.RIM["blue"])
