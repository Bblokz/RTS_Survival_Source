"""Attach C: miniature dunkelgelb AT gun with its trail lunette on the pintle of a canvas-topped olive truck
(the old icon's gun + towing vehicle); an emissive orange arrow drives the gun onto the hitch. Pair: Detach_C."""
import os, sys, math
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.dirname(os.path.dirname(HERE)), HERE]
import pbr_icon_lib as L
import tow_parts as T


def build():
    T.mats()
    yaw = T.stand(tilt=56, lift=0.55, yaw=42)
    root = yaw.parent
    T.truck("Truck", yaw, (0.0, 0, 0))
    T.field_gun("Gun", yaw, (-1.75, 0, 0), trail_lift=3.0, scale=1.15)
    T.attach_arrow("Arrow", 0.75, (-1.45, -0.1, 1.25), -12, root, shaft_w=0.2, head_w=0.46, head_len=0.32)
    return L.default_camera()


L.run("Attach_C", build, rim=T.RIM_BLUE)
