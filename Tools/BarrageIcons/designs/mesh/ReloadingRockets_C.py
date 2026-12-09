"""ReloadingRockets C: the game's Jagdpanther rocket (SM_JagdPantherRocket, T_JagdpantherRocket_* textures);
layout rocket_scenes.scene_c (A: three fanned rockets in a reload cycle, B: stacked rocket pyramid under an arc arrow,
C: big rocket (second behind) with an arc arrow wrapping its tail); emissive orange arrows on the blue hex.
Run: blender.exe -b --factory-startup --python designs/mesh/ReloadingRockets_C.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import game_mesh as GM
import mesh_scenes as S

import rocket_scenes as R


def build():
    S.front_key()
    return R.scene_c("blue")


L.run("ReloadingRockets_C", build, rim=GM.RIM["blue"])
