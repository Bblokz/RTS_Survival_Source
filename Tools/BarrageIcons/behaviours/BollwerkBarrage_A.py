"""Bollwerk barrage, option A: the approved D2 dive - one big HE shell plus two smaller ones diving at -135 deg onto the
glowing crosshair with flame plumes.
Run: blender.exe -b --factory-startup --python behaviours/BollwerkBarrage_A.py -- <out_dir> [samples] [res]"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import pbr_icon_lib as L


def build():
    def he(prefix, s):
        return L.shell(prefix, "fieldgrey", "yellow", case=False, scale=s)

    L.dive_scene(he, [(0.85, -0.05, 1.0, 0.85), (-0.05, 0.85, 1.1, 0.85), (0.3, 0.3, 2.3, 1.6)])
    return L.default_camera()


L.run("BollwerkBarrage_A", build)
