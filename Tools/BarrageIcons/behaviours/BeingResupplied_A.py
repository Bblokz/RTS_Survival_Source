"""Being resupplied, option A: three brass-cased rounds standing upright (tall one in the middle) with a chunky chrome
plus sign with a white enamel face floating beside them. Perspective 3/4 view, extra front-left key.
Run: blender.exe -b --factory-startup --python behaviours/BeingResupplied_A.py -- <out_dir> [samples] [res]"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pbr_icon_lib as L
import _beh_helpers_b as H


def build():
    H.key_light((-5.0, -5.0, 6.0), 200, 0.8, target=(0, 0, 0.8))
    H.exposure(-0.45)
    L.MATS["brass"] = L.mat_metal("BrassDeep", (0.78, 0.52, 0.2), 0.22, 0.36, 0.015)
    white = H.mat_enamel("WhiteEnamel", (0.95, 0.94, 0.9), (0.62, 0.6, 0.56), rough=0.3)
    for i, (x, y, s) in enumerate([(-0.5, 0.12, 0.92), (0.5, 0.12, 0.92), (0.0, -0.05, 1.12)]):
        sh = L.shell(f"R{i}", "fieldgrey", "yellow", case=True, scale=s)
        sh.location = (x, y, 0.6 * s)
        sh.rotation_euler = (0, 0, 0.6 * i)
    root = H.empty("Plus", (0.78, -0.25, 1.55), (math.radians(68), 0, math.radians(-14)))
    outline = H.plus(0.34, 0.12)
    back = H.slab("PlusBack", [outline], 0.0, 0.13, 0.035, L.MATS["chrome"])
    face = H.slab("PlusFace", [H.offset(outline, 0.035)], 0.1, 0.06, 0.012, white)
    H.parent_all(root, [back, face])
    return L.make_camera("Cam", False, 58, (0.0, -7.2, 4.6), (0.12, 0.0, 0.85))


L.run("BeingResupplied_A", build, rim=(1.0, 0.75, 0.4))
