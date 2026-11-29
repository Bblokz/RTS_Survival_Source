"""Stick grenade (T_AB_StickGrenade): grenade-family reference, built 2026-11-29.
M24 Stielhandgranate: field-grey sheet-steel head can with a rolled rim, steel collar, worn wooden handle, screw cap.
Layout (pbr_icon_lib.throw_scene): crosshair lower left like the barrages, dashed orange throw arc from the upper
right to the crosshair, the big grenade tumbling on the arc.
Run: blender.exe -b --factory-startup --python designs/StickGrenade.py -- <out_dir> [samples] [res]"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import pbr_icon_lib as L


def m24(prefix, s):
    wood = L.mat_wood()
    parent = L.bpy.data.objects.new(prefix, None)
    L.link(parent)
    rh, rw = 0.115, 0.3
    parts = [
        L.lathe(prefix + "_Handle", [(0.0, 0.0), (rh * 0.98, 0.0), (rh, 0.04), (rh, 1.42), (0.0, 1.42)], wood),
        L.lathe(prefix + "_Cap", [(0.0, -0.06), (rh * 1.08, -0.06), (rh * 1.12, -0.03), (rh * 1.12, 0.06), (rh * 0.9, 0.08), (0.0, 0.08)], L.MATS["steel"], smooth=60),
        L.lathe(prefix + "_Collar", [(rh * 1.05, 1.36), (rh * 1.25, 1.38), (rh * 1.25, 1.46), (0.0, 1.46)], L.MATS["steel"], smooth=60),
        L.lathe(prefix + "_Head", [(0.0, 1.44), (rw * 0.94, 1.44), (rw, 1.47), (rw * 1.02, 1.5), (rw, 1.53), (rw, 1.9),
                                    (rw * 1.02, 1.93), (rw * 0.96, 1.96), (rw * 0.9, 1.97), (0.0, 1.97)], L.MATS["fieldgrey"], smooth=40),
    ]
    for p in parts:
        p.parent = parent
    parent.scale = (s, s, s)
    return parent


def build():
    L.throw_scene(m24, scale=1.05, at_t=0.26, gap_t=0.09, half_len=0.98, tilt_deg=30.0, spin_deg=20.0)
    return L.default_camera()


L.run("StickGrenade", build)
