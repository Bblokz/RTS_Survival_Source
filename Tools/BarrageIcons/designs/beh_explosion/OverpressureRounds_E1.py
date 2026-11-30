"""Overpressure rounds E1 (impact): HE shell diving onto an angled armour plate; a volumetric fireball bursts at the
nose, a pressure ring spreads along the plate and the plate glows where it tears. Behaviour icon T_Beh_OverpressureRounds."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import _common  # noqa: F401
import math
from mathutils import Vector
import pbr_icon_lib as L
import blast_parts as B


def build():
    plate = B.armour_plate("Plate", (-0.35, -0.35, 0.25), (2.2, 1.6, 0.22), 18.0, L.MATS["gunmetal"], rivets=0)
    hit = Vector((-0.3, -0.25, 0.42))
    d = Vector((-0.7, -0.7, -0.28)).normalized()
    sh = L.shell("Shell", "fieldgrey", "yellow", case=False, scale=1.6)
    L.aim(sh, hit - d * (1.0 * 1.6) + d * 0.06, d, roll=0.4)
    B.blob("Fire", hit + Vector((-0.05, -0.05, 0.05)), 0.55, B.mat_fire_volume("FireV", seed=1.0), seed=2, squash=(1.2, 1.1, 0.55))
    B.blob("Smoke", hit + Vector((-0.25, -0.2, 0.0)), 0.8, B.mat_smoke_volume("SmokeV"), seed=5, squash=(1.2, 1.1, 0.45))
    B.shock_ring("Ring", hit + Vector((0, 0, 0.02)), 0.85, (0.0, -0.3, 1.0))
    # glowing tears in the plate around the hit
    tear = L.mat_emit("Tear", (1.0, 0.45, 0.08), 5.0)
    for i, ang in enumerate((200, 250, 300)):
        a = math.radians(ang)
        L.bar(f"Tear{i}", (0.42, 0.02, 0.03), (hit.x + math.cos(a) * 0.35, hit.y + math.sin(a) * 0.35, hit.z - 0.05), tear, rot=(0, 0, a), bevel=0.005)
    B.sparks("Sp", hit + Vector((0, 0, 0.1)), 16, 0.5, 1.15, seed=7, cone_dir=(0.3, 0.3, 1.0), cone_deg=75)
    return L.default_camera()


L.run("OverpressureRounds_E1", build)
