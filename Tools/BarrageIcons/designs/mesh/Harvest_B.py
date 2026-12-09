"""Harvest B: the game's Panzer IV harvester (hull, SK_PZ4Harvester_Equipment saw arm, crystal cargo, tracks) seen
from the front right, its saw biting into a radixite cluster (SM_Crystals5) with crystal chunks (SM_Crystal1_Debris)
flying off. Run: blender.exe -b --factory-startup --python designs/mesh/Harvest_B.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import game_mesh as GM
import mesh_scenes as S


def build():
    S.front_key(loc=(3.0, -6.0, 6.0))
    objs = S.harvester("crystals")
    cl = GM.load("SM_Crystals5")
    root_cl = GM.group("ClusterRoot", [cl], loc=GM.ue((610, -90, 0)), rot=(0, 0, 70), scale=1.35)
    deb = []
    for i, (p, r) in enumerate((((470, -90, 150), (20, 40, 10)), ((430, 60, 190), (70, 10, 30)), ((520, 70, 120), (10, 80, 60)))):
        d = GM.load("SM_Crystal1_Debris_%d" % i)
        g = GM.group("Deb%d" % i, [d], loc=GM.ue(p), rot=r, scale=1.4)
        deb.append(d)
    allo = objs + [cl] + deb
    return S.frame(allo, az=72, el=22, lens=55)


L.run("Harvest_B", build, rim=GM.RIM["green"])
