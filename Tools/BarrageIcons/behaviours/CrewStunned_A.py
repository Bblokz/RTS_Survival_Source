"""Crew stunned, option A (v3, owner feedback: the game's own Panzer IV turret with real PBR textures): SK_PanzerIV_Turret
(exported read-only to Saved/ActionIconDesigns/turret_src) with the Panzer_IV_G D/N/S maps, 3/4 view from above, gun to
the lower right, three faceted gold stars circling above the cupola on short glowing motion trails.
Run: blender.exe -b --factory-startup --python behaviours/CrewStunned_A.py -- <out_dir> [samples] [res]"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pbr_icon_lib as L
import _beh_helpers_b as H
import _pz4_turret as P
from mathutils import Vector

S = 0.0075                              # UE cm -> scene units
CUPOLA = Vector((-60 * S, 0.0, 96 * S))  # cupola top in turret space


def build():
    H.key_light((-5.0, -4.0, 6.0), 450, 3.0, target=(0, 0, 0.4))
    H.exposure(0.3)
    mat = P.mat_pz4(metal=0.05, dust=0.25, tint=(1.3, 1.22, 1.08))
    gold = H.mat_gold()
    trailm = L.mat_emit("Orbit", (1.0, 0.85, 0.55), 1.4)
    body, _ = P.turret(mat, S, barrel_k=0.45)
    body.location = (0.0, 0.0, 0.02)
    body.rotation_euler = (0, 0, math.radians(-28))
    cup = body.matrix_basis @ CUPOLA
    orbit = H.empty("Orbit", (cup.x, cup.y, cup.z + 0.65), (math.radians(10), math.radians(-6), 0))
    orx, ory = 0.62, 0.48
    for i, a in enumerate([math.radians(d) for d in (100, 215, 335)]):
        s = H.gold_star(f"Star{i}", 0.3, gold, loc=(orx * math.cos(a), ory * math.sin(a), 0),
                        rot=(math.radians(58), math.radians(-12), 0))
        s.parent = orbit
        t = H.tube(f"Trail{i}", [(orx * math.cos(a - 0.3 - k * 0.09), ory * math.sin(a - 0.3 - k * 0.09), 0) for k in range(8)],
                   0.016, trailm)
        t.parent = orbit
        t.visible_shadow = False
    return L.make_camera("Cam", False, 50, (-0.8, -3.6, 7.6), (0.3, 0.0, 0.35))


L.run("CrewStunned_A", build)
