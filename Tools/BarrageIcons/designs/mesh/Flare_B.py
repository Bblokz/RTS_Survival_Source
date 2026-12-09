"""Flare B: close low view of the game's parachute flare: the canopy large overhead, the cartridge burning white-hot
below it and lighting the canopy from underneath; no crosshair.
Run: blender.exe -b --factory-startup --python designs/mesh/Flare_B.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import game_mesh as GM
import mesh_scenes as S

import flare_parts as F


def build():
    S.front_key(energy=300)
    objs, light = F.parachute_flare(burn=1.4)
    GM.group("Flare", objs + [light], loc=(0, 0, 1.0), rot=(8, -12, 30), scale=1.0)
    return S.frame(objs, az=-20, el=-8, lens=60)


L.run("Flare_B", build)
