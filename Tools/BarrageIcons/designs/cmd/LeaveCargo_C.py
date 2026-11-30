"""LeaveCargo C: bail out. Olive tank turret from above with the commander's hatch flung open; a brass crewman
miniature hauls himself out, arm up, while a second one already runs off across the deck."""
import os, sys, math
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.dirname(os.path.dirname(HERE)), HERE]
import pbr_icon_lib as L
import tow_parts as T


def build():
    T.mats()
    yaw = T.stand(tilt=56, lift=0.3, yaw=-20)
    hx, hy, hz = T.turret_hatch("Tur", yaw, scale=0.7)
    B = L.MATS["brass"]
    T.soldier("FigA", B, (hx - 0.03, hy, hz - 0.62), yaw=-150, scale=1.25, pose="climb", parent=yaw)
    T.soldier("FigB", B, (1.0, -0.4, 0.35), yaw=-25, scale=1.1, pose="stepdown", parent=yaw)
    return L.default_camera()


L.run("LeaveCargo_C", build, rim=T.RIM_BLUE)
