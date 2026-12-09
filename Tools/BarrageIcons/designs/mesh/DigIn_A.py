"""DigIn A: the game's Panzer IV G (hull, turret, tracks, desert-camo textures) dug in behind its own sandbag wall
(BP_DiginWall_GerMedium: SM_Ger_MediumTank_Wall1 at z -15), seen from the front left and above, gun over the wall.
Run: blender.exe -b --factory-startup --python designs/mesh/DigIn_A.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import game_mesh as GM
import mesh_scenes as S


def build():
    S.front_key()
    objs = S.pz4_tank(wall=True, sink=45)
    return S.frame(objs, az=58, el=38, lens=55)


L.run("DigIn_A", build, rim=GM.RIM["green"])
