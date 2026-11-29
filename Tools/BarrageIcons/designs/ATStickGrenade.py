"""AT stick grenade (T_AB_ATStickGrenade): grenade-family icon, built 2026-11-29.
Heavy anti-tank stick charge as on the old icon: worn wooden handle, ribbed field-grey steel charge can, and a square
riveted steel plate (the charge face) across the head.
Layout (pbr_icon_lib.throw_scene) like StickGrenade.
Run: blender.exe -b --factory-startup --python designs/ATStickGrenade.py -- <out_dir> [samples] [res]"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import pbr_icon_lib as L


def at_stick(prefix, s):
    wood = L.mat_wood()
    plate_mat = L.mat_paint("PlateGrey", (0.16, 0.17, 0.16), 0.32, 0.5)
    parent = L.bpy.data.objects.new(prefix, None)
    L.link(parent)
    rh, rc = 0.11, 0.24
    parts = [
        L.lathe(prefix + "_Handle", [(0.0, 0.0), (rh * 0.98, 0.0), (rh, 0.04), (rh, 1.15), (0.0, 1.15)], wood),
        L.lathe(prefix + "_Cap", [(0.0, -0.06), (rh * 1.08, -0.06), (rh * 1.12, -0.03), (rh * 1.12, 0.06), (rh * 0.9, 0.08), (0.0, 0.08)],
                L.MATS["steel"], smooth=60),
        L.lathe(prefix + "_Collar", [(rh * 1.05, 1.08), (rh * 1.3, 1.1), (rh * 1.3, 1.2), (0.0, 1.2)], L.MATS["steel"], smooth=60),
    ]
    # ribbed charge can
    prof = [(0.0, 1.17), (rc * 0.9, 1.17), (rc, 1.2)]
    z = 1.22
    for _ in range(4):
        prof += [(rc, z), (rc * 1.07, z + 0.02), (rc * 1.07, z + 0.06), (rc, z + 0.08)]
        z += 0.13
    prof += [(rc, 1.78), (0.0, 1.78)]
    parts.append(L.lathe(prefix + "_Can", prof, L.MATS["fieldgrey"], smooth=40))
    # square plate across the head, with rivets on its face
    ps, pt = 0.82, 0.07
    parts.append(L.bar(prefix + "_Plate", (ps, ps, pt), (0, 0, 1.78 + pt / 2), plate_mat, bevel=0.018))
    k = ps / 2 - 0.08
    for i, (x, y) in enumerate([(k, k), (-k, k), (k, -k), (-k, -k), (0, k), (0, -k), (k, 0), (-k, 0)]):
        rv = L.lathe(f"{prefix}_Rivet{i}", [(0.0, 1.87), (0.025, 1.865), (0.035, 1.85), (0.035, 1.82), (0.0, 1.82)],
                     L.MATS["steel"], segs=20, smooth=80)
        rv.location = (x, y, 0)
        parts.append(rv)
    parts.append(L.lathe(prefix + "_Fuze", [(0.0, 1.9), (0.06, 1.895), (0.08, 1.87), (0.08, 1.84), (0.0, 1.84)], L.MATS["brass"], smooth=60))
    for p in parts:
        p.parent = parent
    parent.scale = (s, s, s)
    return parent


def build():
    sc, at_t, half = 1.0, 0.26, 0.95
    obj = L.throw_scene(at_stick, scale=sc, at_t=at_t, gap_t=0.09, half_len=half, tilt_deg=30.0, spin_deg=35.0)
    # lift the head further toward the camera than throw_scene does so the riveted plate face reads
    end = (-0.95, -0.95, 0.06)
    pos = L.quad_point(L.THROW_START, L.THROW_PEAK, end, at_t)
    axis = (obj.rotation_quaternion @ L.Vector((0, 0, 1)))
    axis = (axis + L.Vector((0, 0, 0.75))).normalized()
    L.aim(obj, pos - axis * half * sc, axis, roll=L.math.radians(35.0))
    return L.default_camera()


L.run("ATStickGrenade", build)
