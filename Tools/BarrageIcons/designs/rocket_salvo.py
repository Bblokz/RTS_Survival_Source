"""Rocket salvo layout for the FireRockets action icons (shared by FireRockets.py / FireRockets_Small.py).
The old icons show rockets flying right in a stacked salvo with no crosshair; the PBR versions keep that layout so
the rockets fill the hex (the grenade batch showed a crosshair layout leaves the object too small at 72 px).
Rocket model + plume materials come from SmallRocketBarrage.py (the 8 cm rocket the barrage icon uses)."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector
import pbr_icon_lib as L
import SmallRocketBarrage as SR

FLIGHT = Vector((1.0, 0.0, -0.12))   # to the right, a touch away from camera


def salvo(placements, band_mat=None):
    """placements: [(x, y, z, scale)], back to front. Returns the rockets."""
    out = []
    for i, (x, y, z, s) in enumerate(placements):
        rk = SR.rocket(f"R{i}", s)
        L.aim(rk, (x, y, z), FLIGHT, roll=0.6 * i)
        if band_mat is not None:
            for ch in rk.children:
                if ch.name.endswith("_Band"):
                    ch.data.materials[0] = band_mat
        nz = -0.25 * SR.Z
        pl = SR.cone(f"Plume{i}", SR.PLUME_LEN * 0.42, 0.65 * SR.R, 2.0 * SR.R, L.MATS["plume"], start=nz)
        pl.parent = rk
        co = SR.cone(f"Core{i}", SR.CORE_LEN, 0.55 * SR.R, 0.85 * SR.R, L.MATS["core"], start=nz)
        co.parent = rk
        out.append(rk)
    return out
