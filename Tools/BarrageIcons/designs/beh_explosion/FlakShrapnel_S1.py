"""Flak shrapnel S1 (airburst): 8.8 flak shell with brass time fuze diving down-left; it bursts at the nose and a
cone of hot steel splinters with glowing streaks fans out ahead. Behaviour icon T_Beh_FlakShrapnel."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import _common  # noqa: F401
import math
from mathutils import Vector
import pbr_icon_lib as L
import blast_parts as B
import shrapnel_parts as S


def build():
    d = Vector((-0.7, -0.7, -0.22)).normalized()
    burst = Vector((-0.2, -0.2, 0.9))
    sh = L.shell("Shell", "fieldgrey", "yellow", case=False, fuze="brass", scale=1.5)
    L.aim(sh, burst - d * (0.9 * 1.5), d, roll=0.3)
    B.blob("Fire", burst + d * 0.08, 0.36, B.mat_fire_volume("FireV", seed=3.0), seed=4, squash=(1.0, 1.0, 0.9))
    B.blob("Smoke", burst + d * 0.05 + Vector((0.1, 0.1, -0.25)), 0.55, B.mat_smoke_volume("SmokeV"), seed=8)
    S.cone_spray("Sh", burst + d * 0.15, d, 18, 40, 0.4, 1.3, size=0.085, seed=11, trail_k=0.3)
    return L.default_camera()


L.run("FlakShrapnel_S1", build)
