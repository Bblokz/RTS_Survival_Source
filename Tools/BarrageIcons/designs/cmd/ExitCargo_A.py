"""ExitCargo A: armoured roof hatch, lid standing open, steel arrow with orange inlay. Matched pair with the other cargo icon (cargo_scenes.hatch_scene, enter=False)."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pbr_icon_lib as L
import base_parts as P
import cargo_scenes as S


def build():
    return S.hatch_scene(False)


L.run("ExitCargo_A", build, rim=P.RIM_BLUE)
