"""Attack C: a gun-sight scope seen down its objective: knurled brass bezel, gunmetal bell, coated dark glass with
the German three-post reticle glowing orange on it. 3/4 view, scope turned slightly toward the camera.
Run: blender.exe -b --factory-startup --python designs/cmd/Attack_C.py -- <out_dir> [samples] [res]"""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector, Matrix
import pbr_icon_lib as L
import combat_parts as P


def build():
    og = L.MATS["emit_orange"]
    parts = []
    body = [(0.78, 0.78), (0.80, 0.95), (0.92, 0.97), (0.96, 0.93), (0.96, 0.55), (0.9, 0.45), (0.55, 0.18),
            (0.42, 0.08), (0.42, -1.45), (0.5, -1.55), (0.52, -1.95), (0.46, -2.02), (0.0, -2.02)]
    parts.append(L.lathe("Body", body, L.MATS["gunmetal"], segs=96))
    parts.append(P.slab("Bezel", [P.knurled(1.02, 0.022, 150), P.circle(0.81)], 0.86, 0.15, 0.012, L.MATS["brass"], res=2))
    parts.append(L.torus("BellRing", 0.95, 0.03, (0, 0, 0.5), L.MATS["steel"]))
    parts.append(L.torus("Mount", 0.44, 0.06, (0, 0, -0.55), L.MATS["steel"]))
    parts.append(L.torus("EyeRing", 0.52, 0.04, (0, 0, -1.6), L.MATS["brass"]))
    parts.append(L.lathe("Lens", [(0.0, 0.965), (0.5, 0.958), (0.8, 0.94), (0.0, 0.94)], P.mat_lens(), segs=96))
    z = 0.968
    for i, (pts) in enumerate((
            [(-0.79, -0.035), (-0.24, -0.035), (-0.24, 0.035), (-0.79, 0.035)],
            [(0.24, -0.035), (0.79, -0.035), (0.79, 0.035), (0.24, 0.035)],
            [(-0.045, -0.79), (0.045, -0.79), (0.045, -0.1), (0.0, -0.02), (-0.045, -0.1)],
            [(-0.24, -0.006), (0.24, -0.006), (0.24, 0.006), (-0.24, 0.006)])):
        o = P.slab(f"Ret{i}", [pts], z, 0.012, 0.003, og, res=1)
        o.location.z = z + 0.006
        parts.append(o)
    g = P.group("Scope", parts)
    g.rotation_euler = (math.radians(45), 0, math.radians(-35))
    g.location = (-0.2, -0.2, 1.6)
    return P.orbit_camera(62, -90, 11.0, 60, (0.2, 0.3, 1.2))


L.run("Attack_C", build, rim=P.RIM)
