"""SwitchWeapon C: three-quarter view of the game's Kar98k lying in front and the StG 44 (SM_Weapon_MP44, MP44_albedo)
lifting away behind it on an emissive orange arc arrow - one weapon swapped for the other.
Run: blender.exe -b --factory-startup --python designs/mesh/SwitchWeapon_C.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import game_mesh as GM
import mesh_scenes as S


def build():
    S.front_key(energy=700)
    a = S.piece("SM_Ger_InfWeapon_Kar", 3.3, (0, -0.4, 0.45), (0, 0, -18))
    b = S.piece("SM_Weapon_MP44", 2.4, (0.2, 0.45, 1.15), (0, -10, -18))
    r = S.arrow_curved("Arc", 0.75, 0.2, 230, 110, 0.36, 0.55, S.accent("blue"), depth=0.12, loc=(-1.25, 0.1, 0.8),
                       rot=(90, 0, -18))
    return S.frame(S.objs_of(a) + S.objs_of(b) + [r], az=-15, el=24, lens=60)


L.run("SwitchWeapon_C", build, rim=GM.RIM["blue"])
