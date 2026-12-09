"""HarvestMetal A: the game's Katzengold ore mound (SM_OreMetal_Katzengold; M_RTS_MetalResource_Ore rebuilt from its
instance parameters: tinted metal crystals under a brown crust) under a glowing mint arrow pointing down into it.
Run: blender.exe -b --factory-startup --python designs/mesh/HarvestMetal_A.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import game_mesh as GM
import mesh_scenes as S


def build():
    S.front_key()
    c = S.placed("Ore", [GM.load("SM_OreMetal_Katzengold", drop_slots=(1,))], 2.8, rot=(0, 0, 15))
    S.arrow_straight("Arrow", 0.95, 0.34, 0.48, 0.9, S.accent("green"), depth=0.16, loc=(0.0, 0.0, 2.35),
                     rot=(0, 90, -122))
    return S.frame(S.objs_of(c) + [L.COLL.objects["Arrow"]], az=-32, el=26, lens=60)


L.run("HarvestMetal_A", build, rim=GM.RIM["green"])
