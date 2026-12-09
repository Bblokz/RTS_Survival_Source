"""SwitchWeapon A: the game's MP40 and Kar98k (SM_Ger_InfWeapon_MP40 / _Kar, infantry weapon atlas textures) crossed
in an X, side-on, ringed by two emissive orange arrows chasing each other (swap).
Run: blender.exe -b --factory-startup --python designs/mesh/SwitchWeapon_A.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import game_mesh as GM
import mesh_scenes as S


def build():
    S.front_key(energy=700, loc=(-2.0, -6.0, 4.5))
    a = S.piece("SM_Ger_InfWeapon_MP40", 2.4, (0, 0.1, 1.3), (0, 32, 0))
    b = S.piece("SM_Ger_InfWeapon_Kar", 3.2, (0, -0.1, 1.3), (0, -32, 180))
    r = S.cycle_arrows("Cycle", 1.15, 0.14, S.accent("blue"), gap=70, start=0, depth=0.12, loc=(0, 0.35, 1.3), rot=(90, 0, 0))
    return S.frame(S.objs_of(a) + S.objs_of(b) + S.objs_of(r), az=0, el=4, lens=60)


L.run("SwitchWeapon_A", build, rim=GM.RIM["blue"])
