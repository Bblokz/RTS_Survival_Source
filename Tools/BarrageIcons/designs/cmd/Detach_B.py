"""Detach B: the Attach_B chain with the middle link (red enamel) broken open and the end link pulled away.
Pair: Attach_B."""
import os, sys, math
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.dirname(os.path.dirname(HERE)), HERE]
import pbr_icon_lib as L
import tow_parts as T


def build():
    T.mats()
    root = T.empty("Root", None, (0, 0, 0.6))
    root.rotation_euler = (math.radians(-42), 0, math.radians(40))
    T.chain(False, root)
    return L.default_camera()


L.run("Detach_B", build, rim=T.RIM_BLUE)
