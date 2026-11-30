"""Attach B: three forged chain links locked together (steel, brass middle link, steel), diagonal; the closed
chain is the link symbol of the old icon made physical. Pair: Detach_B."""
import os, sys, math
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.dirname(os.path.dirname(HERE)), HERE]
import pbr_icon_lib as L
import tow_parts as T


def build():
    T.mats()
    root = T.empty("Root", None, (0, 0, 0.6))
    root.rotation_euler = (math.radians(-42), 0, math.radians(40))
    T.chain(True, root)
    return L.default_camera()


L.run("Attach_B", build, rim=T.RIM_BLUE)
