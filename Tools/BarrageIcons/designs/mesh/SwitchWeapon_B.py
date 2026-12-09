"""SwitchWeapon B: the game's MP40 on top (muzzle right) and MG34 below (muzzle left), side-on, with two emissive
orange arrows between them pointing opposite ways (swap one for the other).
Run: blender.exe -b --factory-startup --python designs/mesh/SwitchWeapon_B.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import game_mesh as GM
import mesh_scenes as S


def build():
    S.front_key(energy=700, loc=(-2.0, -6.0, 4.5))
    a = S.piece("SM_Ger_InfWeapon_MP40", 2.5, (0.15, 0, 1.75), (0, 0, 0))
    b = S.piece("SM_Ger_InfWeapon_MG34", 3.1, (-0.1, 0, 0.55), (0, 0, 180))
    m = S.accent("blue")
    r1 = S.arrow_straight("ToRight", 0.9, 0.16, 0.28, 0.42, m, depth=0.1, loc=(0.3, 0.25, 1.27), rot=(90, 0, 0))
    r2 = S.arrow_straight("ToLeft", 0.9, 0.16, 0.28, 0.42, m, depth=0.1, loc=(-0.3, 0.25, 1.0), rot=(90, 0, 180))
    return S.frame(S.objs_of(a) + S.objs_of(b) + [r1, r2], az=0, el=4, lens=60)


L.run("SwitchWeapon_B", build, rim=GM.RIM["blue"])
