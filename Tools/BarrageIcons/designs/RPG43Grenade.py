"""RPG-43 grenade (T_AB_RPG43Grenade): grenade-family icon, built 2026-11-29.
Soviet RPG-43 HEAT hand grenade: flat-nosed olive cylinder head, conical rear, long olive steel handle with a
sheet-metal collar, and the canvas stabiliser cone with two ribbons unfurling from the handle end.
Layout (pbr_icon_lib.throw_scene) like StickGrenade.
Run: blender.exe -b --factory-startup --python designs/RPG43Grenade.py -- <out_dir> [samples] [res]"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import pbr_icon_lib as L


def mat_canvas():
    m, nt, b = L.new_mat("Canvas")
    b.inputs["Base Color"].default_value = (0.42, 0.37, 0.24, 1)
    b.inputs["Roughness"].default_value = 0.85
    L.bump(nt, b, 0.12, 90.0)
    return m


def rpg43(prefix, s):
    olive = L.mat_paint("RpgOlive", (0.2, 0.2, 0.09), 0.36, 0.52)
    canvas = mat_canvas()
    parent = L.bpy.data.objects.new(prefix, None)
    L.link(parent)
    rh, rw = 0.09, 0.33
    parts = [
        # canvas cone (open) trailing behind the handle end, then the ribbons
        L.lathe(prefix + "_Cone", [(rh * 0.95, 0.06), (0.16, -0.12), (0.24, -0.34), (0.23, -0.36), (0.15, -0.14), (rh * 0.9, 0.04)],
                canvas, smooth=60),
        L.lathe(prefix + "_Handle", [(0.0, 0.0), (rh, 0.0), (rh, 1.05), (0.0, 1.05)], L.MATS["olive"]),
        L.lathe(prefix + "_EndCap", [(0.0, -0.02), (rh * 1.12, -0.02), (rh * 1.15, 0.0), (rh * 1.15, 0.07), (rh * 1.0, 0.09), (0.0, 0.09)],
                L.MATS["gunmetal"], smooth=60),
        L.lathe(prefix + "_Collar", [(rh * 1.0, 0.86), (rh * 1.3, 0.88), (rh * 1.3, 1.02), (rh * 1.0, 1.04), (0.0, 1.04)],
                L.MATS["steel"], smooth=60),
        L.lathe(prefix + "_Head", [(0.0, 1.0), (rh * 1.05, 1.0), (rw * 0.97, 1.32), (rw, 1.35), (rw, 1.78), (rw * 0.97, 1.81),
                                    (rw * 0.9, 1.82), (0.0, 1.82)], olive, smooth=40),
        L.lathe(prefix + "_Band", [(rw * 1.01, 1.42), (rw * 1.03, 1.43), (rw * 1.03, 1.47), (rw * 1.01, 1.48), (rw * 0.9, 1.48),
                                    (rw * 0.9, 1.42)], L.MATS["red"], smooth=80),
        L.lathe(prefix + "_Nose", [(0.0, 1.835), (rw * 0.7, 1.835), (rw * 0.75, 1.82), (rw * 0.75, 1.80), (0.0, 1.80)],
                L.MATS["gunmetal"], smooth=80),
    ]
    for p in parts:
        p.parent = parent
    parent.scale = (s, s, s)
    return parent


def build():
    L.throw_scene(rpg43, scale=1.2, at_t=0.26, gap_t=0.09, half_len=0.8, tilt_deg=30.0, spin_deg=20.0)
    return L.default_camera()


L.run("RPG43Grenade", build)
