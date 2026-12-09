"""Harvest A: the game's spiky radixite cluster (SM_RadixiteCore_2, MI_Crystals2 textures, glowing as in game) under a
thick glowing mint arrow pointing down into it - the old icon's layout made physical.
Run: blender.exe -b --factory-startup --python designs/mesh/Harvest_A.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import game_mesh as GM
import mesh_scenes as S


def build():
    S.front_key()
    c = S.placed("Cluster", [GM.load("SM_RadixiteCore_2")], 2.6, rot=(0, 0, 20))
    S.arrow_straight("Arrow", 0.95, 0.34, 0.48, 0.9, S.accent("green"), depth=0.16, loc=(0.1, 0.0, 2.75),
                     rot=(0, 90, -122))
    return S.frame(S.objs_of(c) + [L.COLL.objects["Arrow"]], az=-32, el=18, lens=60)


L.run("Harvest_A", build, rim=GM.RIM["green"])
