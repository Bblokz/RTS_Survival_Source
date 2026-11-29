"""Small grenade (T_AB_SmallGrenade): grenade-family icon, built 2026-11-29.
M39 Eihandgranate: dark field-grey steel egg with a raised centre seam ring, steel neck and a blue screw-top pull knob.
Layout (pbr_icon_lib.throw_scene) like StickGrenade: crosshair lower left, dashed throw arc, big egg tumbling on it.
Run: blender.exe -b --factory-startup --python designs/SmallGrenade.py -- <out_dir> [samples] [res]"""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import pbr_icon_lib as L


def egg_profile(r, z0, z1, n=28):
    """Top-down egg: blunter bottom, narrower top (max radius below the middle)."""
    pts = []
    for i in range(n + 1):
        a = math.pi * i / n            # 0 = top pole, pi = bottom pole
        t = (1 - math.cos(a)) / 2       # 0 top .. 1 bottom
        z = z1 + (z0 - z1) * t
        rr = r * math.sin(a) * (1.0 - 0.13 * math.cos(a))   # wider toward the bottom
        pts.append((max(rr, 0.0), z))
    return pts


def m39(prefix, s):
    body = L.mat_paint("EggGrey", (0.05, 0.055, 0.055), 0.32, 0.5)
    blue = L.mat_paint("KnobBlue", (0.03, 0.08, 0.3), 0.45, 0.6)
    parent = L.bpy.data.objects.new(prefix, None)
    L.link(parent)
    r, z0, z1 = 0.46, 0.0, 1.22
    zs = 0.55   # seam height (widest part)
    parts = [
        L.lathe(prefix + "_Egg", egg_profile(r, z0, z1), body, smooth=60),
        L.lathe(prefix + "_Seam", [(r * 1.0, zs + 0.05), (r * 1.06, zs + 0.035), (r * 1.07, zs), (r * 1.06, zs - 0.035),
                                    (r * 1.0, zs - 0.05), (r * 0.9, zs - 0.05), (r * 0.9, zs + 0.05)], L.MATS["gunmetal"], smooth=80),
        L.lathe(prefix + "_Neck", [(0.0, 1.36), (0.085, 1.36), (0.095, 1.33), (0.095, 1.2), (0.13, 1.17), (0.13, 1.12), (0.0, 1.12)],
                L.MATS["steel"], smooth=60),
        L.lathe(prefix + "_Knob", [(0.0, 1.66), (0.1, 1.655), (0.16, 1.63), (0.18, 1.58), (0.18, 1.43), (0.16, 1.39),
                                    (0.13, 1.35), (0.0, 1.35)], blue, smooth=50),
    ]
    for p in parts:
        p.parent = parent
    parent.scale = (s, s, s)
    return parent


def build():
    L.throw_scene(m39, scale=1.05, at_t=0.3, gap_t=0.1, half_len=0.8, tilt_deg=200.0, spin_deg=20.0)
    return L.default_camera()


L.run("SmallGrenade", build)
