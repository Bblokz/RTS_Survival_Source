"""Flak shrapnel T1: S3 layout with the old icon's copper round, split at the case mouth: the brass case (glowing
mouth) upper right, the whole copper projectile tumbling away lower left, fireball and shards between."""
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
    rear = S.original_round("Rear", "rear", 0.2, s, jag=0.012, seed=2)
    S.mouth_glow("Rear", rear)
    L.aim(rear, mid - d * (0.2 * s + 0.3), d, roll=0.3)
    nose = S.original_round("Nose", "nose", 0.2, s, jag=0.012, seed=4)
    nd = (d + Vector((0.0, 0.2, 0.3))).normalized()
    L.aim(nose, mid + d * 0.28 - nd * (0.2 * s), nd, roll=1.1)
    B.blob("Fire", mid, 0.3, B.mat_fire_volume("FireV", seed=9.0), seed=6, squash=(1.0, 1.0, 0.8), lumps=0.4)
    B.blob("Smoke", mid + Vector((0.05, 0.05, -0.3)), 0.45, B.mat_smoke_volume("SmokeV", density=10.0), seed=12)
    hot = S.mat_hot_steel("ShHot")
    S.cone_spray("Sh", mid, Vector((0.0, 0.0, 1.0)), 18, 85, 0.35, 0.95, size=0.075, seed=21, trail_k=0.28, mats=[hot])
    return L.default_camera()


L.run("FlakShrapnel_T1", build)
