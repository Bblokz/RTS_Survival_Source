"""Salvage B: the game's destroyed Tiger I wreck from the front right with the salvaged vehicle-parts pile
(SM_ScavObj_VehicleParts2) heaped in front of it - what salvaging yields; no symbols.
Run: blender.exe -b --factory-startup --python designs/mesh/Salvage_B.py -- <out_dir> [samples] [res]"""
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
    p = S.placed("Parts", [GM.load("SM_ScavObj_VehicleParts2")], 4.4, loc=(3.4, -2.6, 0), rot=(0, 0, 30))
    return S.frame(objs + S.objs_of(p), az=40, el=30, lens=55)


L.run("Salvage_B", build, rim=GM.RIM["blue"])
