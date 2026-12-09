"""Flare C: the game's parachute flare tilted in the wind, burning, with the pool of orange light it throws on the ground
below (emissive disc) - illumination of an area.
Run: blender.exe -b --factory-startup --python designs/mesh/Flare_C.py -- <out_dir> [samples] [res]"""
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
    objs, light = F.parachute_flare(burn=1.2)
    GM.group("Flare", objs + [light], loc=(0.2, 0, 1.35), rot=(0, -16, 0), scale=1.0)
    pool = S.glow("Pool", (1.0, 0.2, 0.02), 0.7)
    d = S.P.cylinder("PoolDisc", 0.85, 0.015, (0, 0, 0.01), pool, verts=96, bevel=0)
    d.visible_shadow = False
    rim = S.glow("PoolRim", (1.0, 0.45, 0.1), 1.2)
    L.torus("PoolRing", 0.85, 0.025, (0, 0, 0.02), rim).visible_shadow = False
    meshes = [o for o in L.COLL.objects if o.type == 'MESH' and o.name != "Catcher"]
    return S.frame(meshes, az=-10, el=34, lens=60)


L.run("Flare_C", build)
