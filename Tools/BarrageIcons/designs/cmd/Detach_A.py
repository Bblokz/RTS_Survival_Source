"""Detach A: the Attach_A pintle with the latch flipped open and the lunette eye lifted up-left out of the hook;
a red enamel arrow points away from the hook. Pair: Attach_A."""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.dirname(os.path.dirname(HERE)), HERE]
import pbr_icon_lib as L
import tow_parts as T


def build():
    T.mats()
    root = T.stand(tilt=72, lift=0.7, yaw=25)
    T.hook_coupling(False, root)
    T.detach_arrow("Arrow", 0.8, (-0.3, -0.35, 1.35), 150, root)
    return L.default_camera()


L.run("Detach_A", build, rim=T.RIM_BLUE)
