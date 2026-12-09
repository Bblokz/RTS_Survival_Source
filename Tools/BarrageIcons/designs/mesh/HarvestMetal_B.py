"""HarvestMetal B: the game's Panzer IV harvester carrying its metal cargo (SM_PZ4Harvester_MetalAt100) with the saw
arm biting into a Glaskopf ore mound (SM_OreMetal_Glaskopf), ore chunks (SM_OreMetal_Glaskopf_Debris_0/1) flying off.
Run: blender.exe -b --factory-startup --python designs/mesh/HarvestMetal_B.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import game_mesh as GM
import mesh_scenes as S


def build():
    S.front_key(loc=(3.0, -6.0, 6.0))
    objs = S.harvester("metal")
    ore = GM.load("SM_OreMetal_Glaskopf", drop_slots=(1,))
    GM.group("OreRoot", [ore], loc=GM.ue((660, -60, -10)), rot=(0, 0, 30), scale=0.9)
    deb = []
    for i, (p, r, k) in enumerate((((480, -80, 160), (20, 40, 10), 2.2), ((450, 70, 200), (70, 10, 30), 2.0))):
        d = GM.load("SM_OreMetal_Glaskopf_Debris_%d" % i, drop_slots=(1,))
        GM.group("Deb%d" % i, [d], loc=GM.ue(p), rot=r, scale=k)
        deb.append(d)
    return S.frame(objs + [ore] + deb, az=72, el=22, lens=55)


L.run("HarvestMetal_B", build, rim=GM.RIM["green"])
