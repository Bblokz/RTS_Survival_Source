"""EnterCargo B: truck bed with canvas tilt and tailgate down, glowing orange arrow. Matched pair with the other cargo icon (cargo_scenes.truck_scene, enter=True)."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pbr_icon_lib as L
import base_parts as P
import cargo_scenes as S


def build():
    return S.truck_scene(True)


L.run("EnterCargo_B", build, rim=P.RIM_BLUE)
