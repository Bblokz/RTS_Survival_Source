"""F-1 grenade (T_AB_F1Grenade): Soviet "limonka", built 2026-11-29 on the grenade-family layout (StickGrenade).
Olive cast-iron oval body with the deep 8 x 6 segmented grid, UZRG fuze with the spoon lever and pull ring.
Parts in soviet_grenade_parts.py. Run: blender.exe -b --factory-startup --python designs/F1Grenade.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import soviet_grenade_parts as P

H_TOP = 1.5           # top of the cast body (fuze seat)
ZC, HZ, PW, RMAX = 0.75, 0.8, 2.2, 0.5
G0, G1, ROWS, COLS = 0.1, 1.42, 6, 8
DEPTH, GW, BEV = 0.08, 0.028, 0.035


def r0(z):
    u = min(abs((z - ZC) / HZ), 1.0)
    return RMAX * (1 - u ** PW) ** (1 / PW)


def body_r(a, z):
    R = r0(z)
    if z < G0 - 0.04 or z > G1 + 0.04:
        return R
    rh = (G1 - G0) / ROWS
    fb = (z - G0) / rh
    fbf = fb - math.floor(fb)
    db = min(fbf, 1 - fbf) * rh if G0 <= z <= G1 else abs(z - (G0 if z < G0 else G1))
    fa = a * COLS / (2 * math.pi)
    faf = fa - math.floor(fa)
    da = min(faf, 1 - faf) * 2 * math.pi * R / COLS
    if not (G0 <= z <= G1):
        da = 9.0
    d = min(da, db)
    groove = 1 - P.smoothstep(GW, GW + BEV, d)
    dome = 0.0
    if G0 <= z <= G1:
        dome = 0.018 * (math.sin(math.pi * faf) * math.sin(math.pi * fbf)) ** 0.6
    return R + dome - DEPTH * min(1.0, R / 0.36) * groove


def f1(prefix, s):
    olive = P.mat_worn_paint("F1Olive", P.SOVIET_OLIVE, wear=0.65)
    zinc = L.mat_metal("F1Zinc", (0.52, 0.52, 0.5), 0.32, 0.48, 0.02)
    lever = L.mat_metal("F1Lever", (0.48, 0.49, 0.47), 0.3, 0.45, 0.02)
    parent = L.bpy.data.objects.new(prefix, None)
    L.link(parent)
    parts = [P.param_lathe(prefix + "_Body", 0.03, H_TOP, body_r, olive, segs=320, rings=260, cap_bottom=0.0,
                           cap_top=H_TOP)]
    path = [(0.24, H_TOP + 0.03)]
    for z in (1.44, 1.36, 1.27, 1.18, 1.08, 0.98, 0.9):
        path.append((r0(z) + 0.04 + (0.02 if z < 0.95 else 0.0), z))
    parts += P.uzrg(prefix, H_TOP, path, zinc, lever, L.MATS["steel"])
    for p in parts:
        if p.parent is None:
            p.parent = parent
    parent.scale = (s, s, s)
    return parent


def build():
    L.throw_scene(f1, scale=1.0, at_t=0.39, gap_t=0.15, half_len=1.0, tilt_deg=-55.0, spin_deg=15.0)
    return L.default_camera()


L.run("F1Grenade", build)
