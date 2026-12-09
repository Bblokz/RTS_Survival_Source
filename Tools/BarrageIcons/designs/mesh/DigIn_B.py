"""DigIn B: low head-on view of the game's Panzer IV G sunk into its dig-in behind the sandbag wall, a glowing mint arrow
pressing down above the turret (digging in = lowering the tank).
Run: blender.exe -b --factory-startup --python designs/mesh/DigIn_B.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import game_mesh as GM
import mesh_scenes as S


def build():
    S.front_key()
    objs = S.pz4_tank(wall=True, sink=55, turret_yaw=0)
    a = S.arrow_straight("Arrow", 1.1, 0.4, 0.55, 1.05, S.accent("green"), depth=0.18, loc=(0.0, 0.0, 3.6),
                         rot=(0, 90, 0))
    return S.frame(objs + [a], az=90, el=13, lens=60)


L.run("DigIn_B", build, rim=GM.RIM["green"])
