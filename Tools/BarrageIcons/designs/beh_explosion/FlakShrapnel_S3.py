"""Flak shrapnel S3 (shell torn apart): the round splits in two mid-flight, the base upper right and the fuzed nose
tumbling away lower left, with a fireball and a cloud of glowing steel shards between. Behaviour icon T_Beh_FlakShrapnel."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import _common  # noqa: F401
import math
from mathutils import Vector
import pbr_icon_lib as L
import blast_parts as B
import shrapnel_parts as S


def build():
    d = Vector((-0.7, -0.7, -0.18)).normalized()
    s = 1.45
    mid = Vector((-0.05, -0.05, 0.9))
    rear = S.cut_shell("Rear", "rear", 0.46, seed=2, scale=s)
    L.aim(rear, mid - d * (0.46 * s + 0.28), d, roll=0.3)
    nose = S.cut_shell("Nose", "nose", 0.6, seed=4, scale=s)
    nd = (d + Vector((0.0, 0.25, 0.35))).normalized()   # tumbling away
    L.aim(nose, mid + d * 0.3 - nd * (0.6 * s), nd, roll=1.1)
    B.blob("Fire", mid, 0.32, B.mat_fire_volume("FireV", seed=9.0), seed=6, squash=(1.0, 1.0, 0.8), lumps=0.4)
    B.blob("Smoke", mid + Vector((0.05, 0.05, -0.3)), 0.5, B.mat_smoke_volume("SmokeV", density=10.0), seed=12)
    hot = S.mat_hot_steel("ShHot")
    cold = S.mat_hot_steel("ShCold", glow=0.0, base=(0.2, 0.2, 0.22))
    S.cone_spray("Sh", mid, Vector((0.0, 0.0, 1.0)), 20, 85, 0.35, 1.0, size=0.08, seed=21, trail_k=0.28,
                 mats=[hot, hot, cold])
    return L.default_camera()


L.run("FlakShrapnel_S3", build)
