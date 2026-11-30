"""Overpressure rounds E3 (airburst): the HE shell's nose bursts open into a fireball with a pressure ring and a cone of
hot shrapnel thrown forward; the intact rear half of the shell trails behind. Behaviour icon T_Beh_OverpressureRounds."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import _common  # noqa: F401
from mathutils import Vector
import pbr_icon_lib as L
import blast_parts as B


def build():
    d = Vector((-0.7, -0.7, -0.15)).normalized()
    burst = Vector((-0.55, -0.55, 0.9))
    sh = L.shell("Shell", "fieldgrey", "yellow", case=False, scale=1.6)
    # the ogive sits inside the fireball, the body stays clear of it
    L.aim(sh, burst - d * (0.75 * 1.6), d, roll=0.2)
    B.blob("Fire", burst, 0.5, B.mat_fire_volume("FireV", seed=5.0), seed=6, squash=(1.0, 1.0, 0.85))
    B.blob("Smoke", burst + d * 0.3 + Vector((0, 0, -0.3)), 0.75, B.mat_smoke_volume("SmokeV"), seed=9)
    B.shock_ring("Ring", burst + d * 0.1, 0.72, d)
    B.sparks("Sp", burst, 16, 0.55, 1.0, seed=13, cone_dir=d, cone_deg=65)
    return L.default_camera()


L.run("OverpressureRounds_E3", build)
