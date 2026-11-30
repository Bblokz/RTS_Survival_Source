"""LeaveCargo A: the old icon's "out through the door" made physical and plural: an olive half-track rear door
swung open and three brass soldier miniatures filing out, the big lead figure already on the ground."""
import os, sys, math
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.dirname(os.path.dirname(HERE)), HERE]
import pbr_icon_lib as L
import tow_parts as T


def build():
    T.mats()
    yaw = T.stand(tilt=64, lift=0.45, yaw=-28)
    T.rear_door_hull("Hull", yaw)
    B = L.MATS["brass"]
    T.soldier("FigC", B, (0.12, 0.05, 0.3), yaw=-12, scale=0.85, pose="stepdown", parent=yaw)
    T.soldier("FigB", B, (0.72, -0.12, 0.0), yaw=-20, scale=0.95, pose="walk", parent=yaw)
    T.soldier("FigA", B, (1.38, -0.4, 0.0), yaw=-28, scale=1.12, pose="walk", parent=yaw)
    return L.default_camera()


L.run("LeaveCargo_A", build, rim=T.RIM_BLUE)
