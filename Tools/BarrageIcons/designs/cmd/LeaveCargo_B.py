"""LeaveCargo B: canvas-topped olive truck seen from behind, tailgate dropped and the load space open; a big
emissive orange arrow comes down out of the hold: everyone off."""
import os, sys, math
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.dirname(os.path.dirname(HERE)), HERE]
import pbr_icon_lib as L
import tow_parts as T


def build():
    T.mats()
    yaw = T.stand(tilt=60, lift=0.5, yaw=62)
    root = yaw.parent
    T.truck("Truck", yaw, (0.0, 0, 0), gate_open=True)
    T.attach_arrow("Arrow", 0.8, (-0.15, -0.9, 1.3), -90, root, shaft_w=0.24, head_w=0.54, head_len=0.36, thick=0.12)
    return L.default_camera()


L.run("LeaveCargo_B", build, rim=T.RIM_BLUE)
