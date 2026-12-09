"""ReturnCargo B: the game's radixite core (SM_RadixiteCore_1) inside two glowing mint arrows chasing each other round
it, standing up to face the camera - the old icon's cycle made physical.
Run: blender.exe -b --factory-startup --python designs/mesh/ReturnCargo_B.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import game_mesh as GM
import mesh_scenes as S


def build():
    S.front_key()
    c = S.placed("Core", [GM.load("SM_RadixiteCore_1")], 2.5, rot=(0, 0, 10))
    r = S.cycle_arrows("Cycle", 1.7, 0.28, S.accent("green"), gap=30, start=10, depth=0.14, loc=(0, 0.35, 1.25),
                       rot=(90, 0, -25))
    return S.frame(S.objs_of(c) + S.objs_of(r), az=-25, el=14, lens=60)


L.run("ReturnCargo_B", build, rim=GM.RIM["green"])
