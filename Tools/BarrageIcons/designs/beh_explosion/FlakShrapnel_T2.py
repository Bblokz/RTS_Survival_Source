"""Flak shrapnel T2: S3 exactly, with the old icon's round: torn through the copper projectile, case + base upper
right, ogive lower left, copper and steel shards between."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import _common  # noqa: F401
from mathutils import Vector
import pbr_icon_lib as L
import blast_parts as B
import shrapnel_parts as S


def build():
    S.original_round_mats()
    d = Vector((-0.7, -0.7, -0.18)).normalized()
    s = 1.35
    mid = Vector((-0.05, -0.05, 0.9))
    rear = S.original_round("Rear", "rear", 0.46, s, seed=2)
    L.aim(rear, mid - d * (0.46 * s + 0.28), d, roll=0.3)
    nose = S.original_round("Nose", "nose", 0.6, s, seed=4)
    nd = (d + Vector((0.0, 0.25, 0.35))).normalized()
    L.aim(nose, mid + d * 0.3 - nd * (0.6 * s), nd, roll=1.1)
    B.blob("Fire", mid, 0.32, B.mat_fire_volume("FireV", seed=9.0), seed=6, squash=(1.0, 1.0, 0.8), lumps=0.4)
    B.blob("Smoke", mid + Vector((0.05, 0.05, -0.3)), 0.5, B.mat_smoke_volume("SmokeV", density=10.0), seed=12)
    hot = S.mat_hot_steel("ShHot")
    copper = S.mat_hot_steel("ShCopper", glow=1.5, base=(0.42, 0.15, 0.055))
    S.cone_spray("Sh", mid, Vector((0.0, 0.0, 1.0)), 20, 85, 0.35, 1.0, size=0.075, seed=21, trail_k=0.28,
                 mats=[hot, copper])
    return L.default_camera()


L.run("FlakShrapnel_T2", build)
