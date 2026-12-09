"""Salvage A: the game's destroyed Tiger I (SM_Destroyed_Tiger1 hull, engine deck, turret; rusty scavenge textures)
from the front left inside two emissive orange arrows chasing each other round it - the old recycle icon made physical.
Run: blender.exe -b --factory-startup --python designs/mesh/Salvage_A.py -- <out_dir> [samples] [res]"""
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
    r = S.cycle_arrows("Cycle", 4.3, 0.55, S.accent("blue"), gap=34, start=15, depth=0.2, loc=(0, 0.6, 1.4),
                       rot=(90, 0, 52))
    return S.frame(objs + S.objs_of(r), az=52, el=18, lens=60)


L.run("Salvage_A", build, rim=GM.RIM["blue"])
