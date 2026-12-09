"""DigIn C: steep top-down view from the front left of the game's Panzer IV G inside the horseshoe of its sandbag dig-in
wall, turret turned, so the wall reads as a horseshoe in front of the tank (as in the old icon).
Run: blender.exe -b --factory-startup --python designs/mesh/DigIn_C.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import game_mesh as GM
import mesh_scenes as S


def build():
    S.front_key()
    objs = S.pz4_tank(wall=True, sink=45, turret_yaw=-30)
    return S.frame(objs, az=-35, el=72, lens=55)


L.run("DigIn_C", build, rim=GM.RIM["green"])
