"""Brummbaer shells, option B: two fat 15 cm HE shells standing upright side by side, seen from a low 3/4 angle, with a
short spent brass charge case lying in front of them.
Run: blender.exe -b --factory-startup --python behaviours/BrummbarShells_B.py -- <out_dir> [samples] [res]"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pbr_icon_lib as L
import _beh_helpers_b as H


def build():
    H.key_light((-5.0, -5.0, 5.5), 260, 2.5, target=(0, 0, 0.8))
    H.exposure(-0.2)
    for i, (x, y, rz) in enumerate([(-0.36, 0.18, 0.0), (0.36, -0.05, 0.9)]):
        sh = H.stubby_shell(f"S{i}", r=0.3, length=1.55)
        sh.location = (x, y, 0)
        sh.rotation_euler = (0, 0, rz)
    # spent charge case lying on its side: brass tube with a rim, open mouth, copper primer
    cprof = [(0.17, 0.0), (0.178, 0.02), (0.178, 0.06), (0.165, 0.07), (0.16, 0.62), (0.15, 0.62), (0.15, 0.08),
             (0.0, 0.08)]
    case = L.lathe("Case", cprof, L.MATS["brass"])
    case.rotation_euler = (0, math.radians(90), math.radians(-28))
    case.location = (-0.05, -0.62, 0.178)
    prim = H.cyl("Primer", 0.04, 0.01, (0, 0, -0.003), L.MATS["copper"])
    prim.parent = case
    return L.make_camera("Cam", False, 58, (0.9, -6.6, 3.6), (0.0, 0.0, 0.62))


L.run("BrummbarShells_B", build)
