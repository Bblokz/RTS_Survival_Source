"""ReturnCargo A: the game's loaded Panzer IV harvester (hull, saw arm, SM_PZ4Harvester_CrystalsAt100 cargo, tracks)
from the front left, a thick glowing mint U-turn arrow on the ground swinging round its rear: heading back with the load.
Run: blender.exe -b --factory-startup --python designs/mesh/ReturnCargo_A.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import game_mesh as GM
import mesh_scenes as S


def build():
    S.front_key()
    objs = S.harvester("crystals")
    a = S.arrow_curved("UTurn", 3.0, 0.62, 70, 300, 0.95, 1.45, S.accent("green"), depth=0.14, loc=(-1.2, 0, 0.12))
    return S.frame(objs + [a], az=-55, el=42, lens=55)


L.run("ReturnCargo_A", build, rim=GM.RIM["green"])
