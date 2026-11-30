"""EnterCargo C: steel doorway with open leaf and a brass running-soldier statuette (relief), orange arrow. Matched pair with the other cargo icon (cargo_scenes.door_scene, enter=True)."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pbr_icon_lib as L
import base_parts as P
import cargo_scenes as S


def build():
    return S.door_scene(True)


L.run("EnterCargo_C", build, rim=P.RIM_BLUE)
