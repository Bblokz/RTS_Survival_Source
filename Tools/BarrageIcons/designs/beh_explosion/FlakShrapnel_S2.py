"""Flak shrapnel S2 (fragment ring): cased 8.8 flak round lying nose up-right, a ring of steel splinters and a
pressure ring blasting out of its waist. Behaviour icon T_Beh_FlakShrapnel."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import _common  # noqa: F401
import math
from mathutils import Vector
import pbr_icon_lib as L
import blast_parts as B
import shrapnel_parts as S


def build():
    a = Vector((0.6, 0.6, 0.55)).normalized()   # tilted to camera: the ring reads as an ellipse
    s = 1.05
    sh = L.shell("Shell", "fieldgrey", "yellow", case=True, fuze="brass", scale=s)
    base = -a * (0.2 * s)
    L.aim(sh, base, a, roll=0.4)
    waist = base + a * (0.42 * s) + Vector((0, 0, 0.05))
    B.blob("Fire", waist, 0.3, B.mat_fire_volume("FireV", seed=7.0), seed=3, squash=(1.0, 1.0, 0.7), lumps=0.35)
    B.shock_ring("Ring", waist, 0.8, a, thick=0.009)
    S.ring_spray("Sh", waist, a, 16, 0.4, 0.95, spread_deg=10, size=0.08, seed=5, trail_k=0.32)
    return L.default_camera()


L.run("FlakShrapnel_S2", build)
