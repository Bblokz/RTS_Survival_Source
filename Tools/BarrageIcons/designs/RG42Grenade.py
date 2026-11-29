"""RG-42 grenade (T_AB_RG42Grenade): Soviet sheet-metal can grenade, built 2026-11-29 on the grenade-family layout.
Plain olive cylinder with rolled lid/bottom seams, two pressed ribs and the vertical lap seam, domed lid with the
UZRG fuze (spoon lever over the lid seam, pull ring). Parts in soviet_grenade_parts.py.
Run: blender.exe -b --factory-startup --python designs/RG42Grenade.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import soviet_grenade_parts as P

R = 0.5


def bead(z, h=0.06, out=0.035):
    """Rolled seam / pressed rib, top-down profile points at radius R."""
    return [(R, z + h / 2), (R + out * 0.7, z + h * 0.4), (R + out, z), (R + out * 0.7, z - h * 0.4), (R, z - h / 2)]


def rg42(prefix, s):
    olive = P.mat_worn_paint("RG42Olive", (0.15, 0.2, 0.075), rough=(0.38, 0.55), wear=0.7, edge=(0.5, 0.56),
                             bump_str=0.03)
    zinc = L.mat_metal("RG42Zinc", (0.52, 0.52, 0.5), 0.32, 0.48, 0.02)
    lever = L.mat_metal("RG42Lever", (0.48, 0.49, 0.47), 0.3, 0.45, 0.02)
    parent = L.bpy.data.objects.new(prefix, None)
    L.link(parent)
    prof = [(0.0, 1.9), (0.2, 1.9), (0.205, 1.87), (0.32, 1.845), (0.43, 1.815), (0.48, 1.795)]
    prof += bead(1.765, 0.07, 0.045)
    prof += bead(1.2, 0.05, 0.018)
    prof += bead(0.6, 0.05, 0.018)
    prof += bead(0.055, 0.07, 0.045)
    prof += [(0.47, 0.0), (0.0, 0.0)]
    parts = [L.lathe(prefix + "_Can", prof, olive, segs=128, smooth=35)]
    # vertical lap seam, turned toward the camera side (local +Y)
    a = math.radians(115)
    seam = L.bar(prefix + "_Seam", (0.07, 0.022, 1.6), (R * math.cos(a), R * math.sin(a), 0.9), olive,
                 rot=(0, 0, a), bevel=0.008)
    parts.append(seam)
    path = [(0.25, 1.95), (0.36, 1.9), (0.47, 1.86), (0.565, 1.81), (0.585, 1.74), (0.54, 1.64), (0.53, 1.47),
            (0.545, 1.32)]
    parts += P.uzrg(prefix, 1.9, path, zinc, lever, L.MATS["steel"])
    for p in parts:
        if p.parent is None:
            p.parent = parent
    parent.scale = (s, s, s)
    return parent


def build():
    L.throw_scene(rg42, scale=0.9, at_t=0.39, gap_t=0.15, half_len=1.15, tilt_deg=-55.0, spin_deg=15.0)
    return L.default_camera()


L.run("RG42Grenade", build)
