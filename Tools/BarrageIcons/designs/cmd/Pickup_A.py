"""Pickup A: a Kar98k (butt lower left, muzzle upper right, as in the old icon) with its muzzle lifted toward the
camera, and a thick bevelled brass up-arrow over its middle. Top-down 3/4 view.
Run: blender.exe -b --factory-startup --python designs/cmd/Pickup_A.py -- <out_dir> [samples] [res]"""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector, Matrix
import pbr_icon_lib as L
import combat_parts as P


def build():
    rif = P.kar98k("Kar", 1.0, sling=True)
    yaw, lift = math.radians(34), math.radians(12)
    c = Vector((P.KAR_CENTER[0], P.KAR_CENTER[1], 0))
    rif.rotation_euler = (0, -lift, yaw)
    rif.location = Vector((0.0, -0.25, 0.25)) - rif.rotation_euler.to_matrix() @ c
    arrow = P.slab("Arrow", [P.up_arrow(0.95, 0.26, 0.66, 0.42, -0.475)], 0.0, 0.14, 0.035, L.MATS["brass"], res=4)
    arrow.location = (-0.52, 0.42, 0.42)
    return P.orbit_camera(72, -90, 11.0, 62, (0.0, 0.0, 0.2))


L.run("Pickup_A", build, rim=P.RIM)
