"""Flak shrapnel T3: the old icon's pose (round on the diagonal, nose up-right) torn in two mid-projectile; the
ogive flies on up-right, the case stays lower left, a burst of fire and shards breaks out of the gap."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import _common  # noqa: F401
from mathutils import Vector
import pbr_icon_lib as L
import blast_parts as B
import shrapnel_parts as S


def build():
    S.original_round_mats()
    a = Vector((0.7, 0.7, 0.14)).normalized()
    s = 1.3
    mid = Vector((0.1, 0.1, 0.9))
    rear = S.original_round("Rear", "rear", 0.46, s, seed=3)
    S.mouth_glow("Rear", rear)
    L.aim(rear, mid - a * (0.46 * s + 0.22), a, roll=0.2)
    nose = S.original_round("Nose", "nose", 0.6, s, seed=5)
    nd = (a + Vector((0.12, -0.12, 0.2))).normalized()
    L.aim(nose, mid + a * 0.24 - nd * (0.6 * s), nd, roll=0.9)
    B.blob("Fire", mid, 0.3, B.mat_fire_volume("FireV", seed=4.0), seed=8, squash=(1.0, 1.0, 0.8), lumps=0.4)
    B.blob("Smoke", mid + Vector((-0.05, 0.05, -0.3)), 0.45, B.mat_smoke_volume("SmokeV", density=10.0), seed=14)
    hot = S.mat_hot_steel("ShHot")
    copper = S.mat_hot_steel("ShCopper", glow=1.5, base=(0.42, 0.15, 0.055))
    S.ring_spray("Sh", mid, a, 18, 0.35, 0.95, spread_deg=25, size=0.075, seed=9, trail_k=0.28, mats=[hot, copper])
    return L.default_camera()


L.run("FlakShrapnel_T3", build)
