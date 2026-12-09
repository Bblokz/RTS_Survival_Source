"""ReturnCargo C: high side view of the game's harvester cargo bin heaped with radixite
(SM_PZ4Harvester_Hull + SM_PZ4Harvester_CrystalsAt100), a straight glowing mint arrow above pointing back (screen left) to base.
Run: blender.exe -b --factory-startup --python designs/mesh/ReturnCargo_C.py -- <out_dir> [samples] [res]"""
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
    a = S.arrow_straight("Back", 2.4, 0.55, 0.9, 1.4, S.accent("green"), depth=0.16, loc=(-1.6, 0.0, 3.55),
                         rot=(0, 0, 180))
    return S.frame(objs + [a], az=-8, el=36, lens=55)


L.run("ReturnCargo_C", build, rim=GM.RIM["green"])
