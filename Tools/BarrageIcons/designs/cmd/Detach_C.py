"""Detach C: the Attach_C gun rolled back off the truck, trail dropped to the ground; a red enamel arrow
points the gun away from the truck. Pair: Attach_C."""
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
    T.field_gun("Gun", yaw, (-2.45, 0, 0), trail_lift=-9.0, scale=1.15)
    T.detach_arrow("Arrow", 0.75, (-0.75, -0.1, 1.15), 192, root, shaft_w=0.2, head_w=0.46, head_len=0.32)
    return L.default_camera()


L.run("Detach_C", build, rim=T.RIM_BLUE)
