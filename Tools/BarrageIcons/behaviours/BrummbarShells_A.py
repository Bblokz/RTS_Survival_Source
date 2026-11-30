"""Brummbaer shells, option A: hero shot of one fat, short 15 cm HE shell floating at an angle, nose to the upper right:
field grey, yellow HE band, two copper driving bands, brass fuze with steel cap.
Run: blender.exe -b --factory-startup --python behaviours/BrummbarShells_A.py -- <out_dir> [samples] [res]"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pbr_icon_lib as L
import _beh_helpers_b as H


def build():
    sh = H.stubby_shell("S0", r=0.3, length=1.55)
    L.aim(sh, (-0.55, -0.42, 0.35), (0.72, 0.56, 0.42), roll=0.3)
    return L.make_camera("Cam", False, 60, (0.0, -1.2, 9.0), (0.0, 0.0, 0.6))


L.run("BrummbarShells_A", build)
