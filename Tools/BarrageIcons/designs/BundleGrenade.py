"""Bundle grenade (T_AB_BundleGrenade): geballte Ladung, grenade family, built 2026-11-29.
One complete M24 stick grenade with six extra M24 heads (handles removed) strapped around its head with wire.
Layout (pbr_icon_lib.throw_scene) like StickGrenade: crosshair lower left, dashed throw arc, the bundle tumbling.
Run: blender.exe -b --factory-startup --python designs/BundleGrenade.py -- <out_dir> [samples] [res]"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import pbr_icon_lib as L

RH, RW = 0.115, 0.3
HEAD_PROFILE = [(0.0, 1.44), (RW * 0.94, 1.44), (RW, 1.47), (RW * 1.02, 1.5), (RW, 1.53), (RW, 1.9),
                (RW * 1.02, 1.93), (RW * 0.96, 1.96), (RW * 0.9, 1.97), (0.0, 1.97)]


def head(name, mat, x, y, z0=0.0):
    prof = [(r, z + z0) for r, z in HEAD_PROFILE]
    o = L.lathe(name, prof, mat, smooth=40)
    o.location = (x, y, 0)
    return o


def bundle(prefix, s):
    wood = L.mat_wood()
    grey = L.MATS["fieldgrey"]
    parent = L.bpy.data.objects.new(prefix, None)
    L.link(parent)
    parts = [
        L.lathe(prefix + "_Handle", [(0.0, 0.0), (RH * 0.98, 0.0), (RH, 0.04), (RH, 1.42), (0.0, 1.42)], wood),
        L.lathe(prefix + "_Cap", [(0.0, -0.06), (RH * 1.08, -0.06), (RH * 1.12, -0.03), (RH * 1.12, 0.06), (RH * 0.9, 0.08), (0.0, 0.08)], L.MATS["steel"], smooth=60),
        L.lathe(prefix + "_Collar", [(RH * 1.05, 1.36), (RH * 1.25, 1.38), (RH * 1.25, 1.46), (0.0, 1.46)], L.MATS["steel"], smooth=60),
        head(prefix + "_Head", grey, 0, 0),
    ]
    # six handle-less heads around the centre one, slightly staggered along the axis like a hand-tied charge
    d = RW * 2.02
    for i in range(6):
        a = math.radians(30 + 60 * i)
        parts.append(head(f"{prefix}_Ring{i}", grey, d * math.cos(a), d * math.sin(a), 0.015 * ((i % 2) * 2 - 1)))
    # wire straps: two bands around the cluster (hexagonal ring of radius d + RW)
    wire = L.mat_metal("Wire", (0.45, 0.43, 0.4), 0.3, 0.5, 0.0)
    Rb = d + RW + 0.012
    for j, z in enumerate((1.6, 1.82)):
        parts.append(L.torus(f"{prefix}_Wire{j}", Rb, 0.016, (0, 0, z), wire))
    # twisted wire knot where the straps close
    parts.append(L.bar(prefix + "_Knot", (0.05, 0.06, 0.3), (Rb + 0.02, 0, 1.71), wire, bevel=0.02))
    for p in parts:
        p.parent = parent
    parent.scale = (s, s, s)
    return parent


def build():
    L.throw_scene(bundle, scale=0.8, at_t=0.26, gap_t=0.1, half_len=1.1, tilt_deg=30.0, spin_deg=20.0)
    return L.default_camera()


L.run("BundleGrenade", build)
