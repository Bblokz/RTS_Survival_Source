"""Huge shell barrage (T_AimAbility_HugeShellBarrage): Brummbaer 15 cm sIG / StuH 43 HE shell in the D2 look.
ONE massive round (fatter and longer than the 10.5 cm HE shell, two copper driving bands, field grey with a yellow HE
band, heavy brass nose fuze) diving at -135 deg with a big flame plume onto the glowing crosshair.
Run: blender.exe -b --factory-startup --python designs/HugeShellBarrage.py -- <out_dir> [samples] [res]"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import pbr_icon_lib as L

HUGE_R = L.SHELL_R * 1.55     # much fatter body than the HE shell
NOSE_Z = 1.35                 # fuze tip (the HE shell is 1.0 long at radius 0.15)
DIVE = (-0.55, -0.55, -0.62)  # still -135 deg on screen, steeper so the fat shell is shorter on screen


def huge_shell(prefix, scale=1.0):
    """15 cm sIG HE shell, nose on +Z, base at z 0. Profile after render_rounds.py round_he(3.2, 2)."""
    r = HUGE_R
    k = r / 0.195                 # fuze radii were drawn for r 0.195
    t = NOSE_Z                    # fuze tip
    parent = L.link(L.bpy.data.objects.new(prefix, None))
    parts = []
    # body: boat-tail base, long cylinder, blunt ogive up to the fuze seat
    nose = L.ogive(r, t - 0.55, t - 0.2, 0.068 * k, n=18)
    prof = [(0.0, t - 0.198)] + [(rr, z) for rr, z in reversed(nose)]
    prof += [(r, 0.27), (r * 0.985, 0.26), (r * 0.985, 0.08), (r * 0.93, 0.03), (r * 0.86, 0.012), (0.0, 0.01)]
    parts.append(L.lathe(prefix + "_Body", prof, L.MATS["fieldgrey"]))
    # heavy nose fuze (Kl.AZ 23 style): brass body with a collar, steel cap
    parts.append(L.lathe(prefix + "_Fuze", [(0.074 * k, t - 0.215), (0.078 * k, t - 0.2), (0.078 * k, t - 0.175),
                                            (0.070 * k, t - 0.17), (0.066 * k, t - 0.13), (0.056 * k, t - 0.08),
                                            (0.046 * k, t - 0.05), (0.0, t - 0.05)], L.MATS["brass"], smooth=40))
    parts.append(L.lathe(prefix + "_FuzeCap", [(0.0, t), (0.018 * k, t - 0.003), (0.034 * k, t - 0.015),
                                               (0.044 * k, t - 0.035), (0.047 * k, t - 0.055), (0.0, t - 0.055)],
                         L.MATS["steel"]))
    # yellow HE band on the shoulder
    b0, b1 = t - 0.70, t - 0.60
    rb = r * 1.004
    parts.append(L.lathe(prefix + "_Band", [(rb, b1), (rb, b0), (r * 0.9, b0), (r * 0.9, b1), (rb, b1)],
                         L.MATS["yellow"], smooth=80))
    # two copper driving bands
    for i, (z0, z1) in enumerate([(0.205, 0.255), (0.125, 0.175)]):
        parts.append(L.lathe(f"{prefix}_Drive{i}", [(r, z1 + 0.008), (r * 1.06, z1), (r * 1.06, z0), (r, z0 - 0.008),
                                                     (r * 0.9, z0 - 0.008), (r * 0.9, z1 + 0.008)],
                             L.MATS["copper"], smooth=60))
    for p in parts:
        p.parent = parent
    parent.scale = (scale, scale, scale)
    return parent


def build():
    L.dive_scene(huge_shell, [(0.48, 0.48, 2.55, 1.5)], trail_len=1.8, trail_r=HUGE_R * 0.95, direction=DIVE)
    return L.default_camera()


L.run("HugeShellBarrage", build)
