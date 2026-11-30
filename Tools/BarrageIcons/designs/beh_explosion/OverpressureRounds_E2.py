"""Overpressure rounds E2 (pressure wave): HE shell bursting out of an expanding fireball, a bright shockwave ring
around it at right angles to its flight, smoke shroud behind. Behaviour icon T_Beh_OverpressureRounds."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import _common  # noqa: F401
from mathutils import Vector
import pbr_icon_lib as L
import blast_parts as B


def build():
    d = Vector((-0.7, -0.7, -0.15)).normalized()
    centre = Vector((0.15, 0.15, 1.2))
    B.blob("Fire", centre + Vector((0.55, 0.55, -0.45)), 0.75, B.mat_fire_volume("FireV", seed=3.0), seed=4)
    B.blob("Smoke", centre + Vector((0.8, 0.8, -0.7)), 1.05, B.mat_smoke_volume("SmokeV"), seed=8, squash=(1.1, 1.1, 0.8))
    sh = L.shell("Shell", "fieldgrey", "yellow", case=False, scale=1.6)
    L.aim(sh, centre - d * 0.75, d, roll=0.3)
    B.shock_ring("Ring", centre - d * 0.35, 0.62, d)
    B.shock_ring("Ring2", centre - d * 0.75, 0.9, d, strength=1.2)
    B.sparks("Sp", centre + Vector((0.55, 0.55, -0.4)), 12, 0.6, 1.1, seed=11, cone_dir=(0.6, 0.6, 0.2), cone_deg=70)
    return L.default_camera()


L.run("OverpressureRounds_E2", build)
