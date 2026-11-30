"""Attach A: towing pintle (J hook, horn up) on an olive rear plate with a gun's lunette eye hanging in the bowl,
latch closed; an emissive orange arrow drops into the hook. Pair: Detach_A."""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.dirname(os.path.dirname(HERE)), HERE]
import pbr_icon_lib as L
import tow_parts as T


def build():
    T.mats()
    root = T.stand(tilt=72, lift=0.7, yaw=25)
    T.hook_coupling(True, root)
    T.attach_arrow("Arrow", 0.75, (-0.05, -0.35, 2.3), -90, root)
    return L.default_camera()


L.run("Attach_A", build, rim=T.RIM_BLUE)
