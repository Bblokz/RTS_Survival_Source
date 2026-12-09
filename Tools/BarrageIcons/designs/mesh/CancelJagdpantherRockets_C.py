"""CancelJagdpantherRockets C: the ReloadingRockets C rockets (rocket_scenes.scene_c, no arrows) re-rendered with the
warm red rim for the red-hex cancel texture (the compositor adds the cancel cross).
Run: blender.exe -b --factory-startup --python designs/mesh/CancelJagdpantherRockets_C.py -- <out_dir> [samples] [res]"""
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
    return R.scene_c("red", arrows=False)


L.run("CancelJagdpantherRockets_C", build, rim=GM.RIM["red"])
