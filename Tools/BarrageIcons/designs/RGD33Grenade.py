"""RGD-33 grenade (T_AB_RGD33Grenade): Soviet stick grenade, built 2026-11-29 on the grenade-family layout.
Dark-green head with the clip-on diamond-pattern fragmentation sleeve, steel collar with the safety slider and its
red mark, metal handle with the sliding grip sleeve and end cap. Parts in soviet_grenade_parts.py.
Run: blender.exe -b --factory-startup --python designs/RGD33Grenade.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import soviet_grenade_parts as P

S0, S1, RS = 1.2, 1.88, 0.3          # fragmentation sleeve
N, PITCH = 10, 0.16
DEPTH, GW, BEV = 0.04, 0.012, 0.028


def sleeve_r(a, z):
    fa = a * N / (2 * math.pi)
    w = (z - S0) / PITCH
    d = 9.0
    for v in (fa + w, fa - w):
        f = v - math.floor(v)
        d = min(d, min(f, 1 - f))
    d *= 0.135                       # cell units -> model units (perpendicular groove spacing)
    groove = 1 - P.smoothstep(GW, GW + BEV, d)
    edge = P.smoothstep(0.0, 0.04, min(z - S0, S1 - z))   # plain band at both ends
    return RS + 0.012 - DEPTH * groove * edge


def rgd33(prefix, s):
    green = P.mat_worn_paint("RGD33Green", (0.085, 0.14, 0.055), wear=0.75, edge=(0.5, 0.57))
    handle = P.mat_worn_paint("RGD33Handle", (0.1, 0.105, 0.1), rough=(0.32, 0.45), wear=0.45, edge=(0.52, 0.58),
                              bump_str=0.03, metal=(0.58, 0.58, 0.6))
    steel = L.mat_metal("RGD33Steel", (0.5, 0.51, 0.52), 0.28, 0.42, 0.02)
    parent = L.bpy.data.objects.new(prefix, None)
    L.link(parent)
    rh = 0.135
    parts = [
        L.lathe(prefix + "_Cap", [(0.0, 0.08), (0.15, 0.08), (0.165, 0.06), (0.165, -0.03), (0.15, -0.05), (0.0, -0.05)], steel, smooth=60),
        L.lathe(prefix + "_Handle", [(0.0, 1.1), (rh, 1.1), (rh, 0.06), (0.0, 0.06)], handle),
        L.lathe(prefix + "_Grip", [(0.0, 1.06), (rh * 1.12, 1.06), (rh * 1.16, 1.04), (rh * 1.16, 0.74), (rh * 1.12, 0.72),
                                   (0.0, 0.72)], handle, smooth=50),
        L.lathe(prefix + "_Collar", [(0.0, 1.17), (0.21, 1.17), (0.215, 1.15), (0.215, 1.08), (0.16, 1.05), (0.0, 1.05)], steel, smooth=50),
        L.lathe(prefix + "_Head", [(0.0, 2.0), (0.12, 1.995), (0.2, 1.975), (0.245, 1.94), (0.255, 1.9), (0.255, 1.16),
                                   (0.0, 1.16)], green, smooth=40),
        P.param_lathe(prefix + "_Sleeve", S0, S1, sleeve_r, green, segs=288, rings=200),
        L.lathe(prefix + "_SleeveLip", [(RS + 0.005, S1 + 0.025), (RS + 0.02, S1), (RS + 0.02, S1 - 0.03), (0.0, S1 - 0.03)], green, smooth=60),
        L.lathe(prefix + "_SleeveBase", [(RS + 0.02, S0 + 0.03), (RS + 0.02, S0), (RS + 0.005, S0 - 0.025), (0.0, S0 - 0.025)], green, smooth=60),
    ]
    # safety slider on the collar, turned toward the camera (local +Y), with the red "armed" mark beside it
    parts.append(L.bar(prefix + "_Slider", (0.09, 0.05, 0.2), (0.0, 0.215, 1.0), steel, bevel=0.012))
    red = L.lathe(prefix + "_Mark", [(0.0, 0.012), (0.04, 0.012), (0.04, -0.012), (0.0, -0.012)], L.MATS["red"], segs=24, smooth=60)
    red.rotation_euler = (math.radians(-90), 0, 0)
    red.location = (0.11, 0.2, 1.11)
    parts.append(red)
    for p in parts:
        if p.parent is None:
            p.parent = parent
    parent.scale = (s, s, s)
    return parent


def build():
    L.throw_scene(rgd33, scale=1.1, at_t=0.26, gap_t=0.09, half_len=0.98, tilt_deg=30.0, spin_deg=20.0)
    return L.default_camera()


L.run("RGD33Grenade", build)
