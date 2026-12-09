"""Flare A: the game's parachute flare (SM_Flare_Parachute + SM_Flare_Cartridge, burning) drifting down over the
barrage icons' glowing orange crosshair on the ground - the old icon's layout with the real meshes.
Run: blender.exe -b --factory-startup --python designs/mesh/Flare_A.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import game_mesh as GM
import mesh_scenes as S

import flare_parts as F


def build():
    S.front_key()
    objs, light = F.parachute_flare()
    root = GM.group("Flare", objs + [light], loc=(0, 0, 1.15), scale=1.0)
    L.reticle("Ret", (0, 0.1, 0.03), 0.62, S.glow("RetOrange", (1.0, 0.22, 0.02), 1.0), 0.03)
    meshes = [o for o in L.COLL.objects if o.type == 'MESH' and o.name != "Catcher"]
    return S.frame(meshes, az=-10, el=30, lens=60)


L.run("Flare_A", build)
