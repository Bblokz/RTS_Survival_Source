"""Measures an atlas per used region with the formulas of the outside audit of 29 December (V:/RR_Velbert/codex/audit_pbr/run.log): luminance spread L (0..255), hue bands, share of the
biggest colour, normal tilt mean / share under 2 degrees, roughness and metallic 5th to 95th percentile.   python region_audit.py [folder with T_VEL_GUN_Works_*.png ...]"""
import sys

import numpy as np
from PIL import Image

import vg_raster as R

REGIONS = {"case heap": (("CaseHeap",), "BRASS"), "spent cases": (("CaseRack", "CaseHeap"), "BRASS"), "sandbag walls": (("BagWall0", "BagWall1", "BagWall2"), "SACK"), "all brass": (None, "BRASS"), "all sacking": (None, "SACK")}


def regions(atlas="Works", size=2048):
    d = np.load("V:/RR_Velbert/blender/guns/atlas_%s.npz" % atlas)
    idx, _ = R.rasterize(d["uv"], size)
    t = np.maximum(idx, 0)
    mods, tags = [str(q) for q in d["mods"]], [str(q) for q in d["tags"]]
    out = {}
    for name, (which, tag) in REGIONS.items():
        ok = d["tag"] == tags.index(tag)
        if which:
            ok &= np.isin(d["mod"], [mods.index(q) for q in which])
        out[name] = ok[t] & (idx >= 0)
    return d, idx, out


def measure(p, n, o):
    p = p.astype(np.int32)
    lum = p @ np.array([.2126, .7152, .0722])
    top = np.bincount((p >> 4) @ np.array([256, 16, 1]), minlength=4096).max() / len(p) * 100
    mx, mn = p.max(1), p.min(1)
    delta = mx - mn
    a, c, z = p.T
    h = np.where(mx == a, (c - z) / np.maximum(delta, 1), np.where(mx == c, 2 + (z - a) / np.maximum(delta, 1), 4 + (a - c) / np.maximum(delta, 1))) % 6
    hues = (np.bincount((h[(delta >= 18) & (delta >= .2 * mx)] * 2).astype(int), minlength=12) >= max(.05 * len(p), 1)).sum()
    v = n.astype(np.float32) / 127.5 - 1
    tilt = np.degrees(np.arctan2(np.hypot(v[:, 0], v[:, 1]), v[:, 2]))
    r, m = o[:, 1] / 255., o[:, 2] / 255.
    return "L %.1f (mean %.0f, 99 %% %.0f)  hues %d  top %.0f %%  tilt %.1f / %.0f %% under 2  rough %.2f-%.2f  metal %.2f-%.2f (%.0f %% over .8)" % (
        lum.std(), lum.mean(), np.percentile(lum, 99), hues, top, tilt.mean(), (tilt < 2).mean() * 100, *np.percentile(r, [5, 95]), *np.percentile(m, [5, 95]), (m >= .8).mean() * 100)


if __name__ == "__main__":
    _d, _i, reg = regions()
    for folder in sys.argv[1:] or ["V:/RR_Velbert/guns/tex/"]:
        im = [np.asarray(Image.open("%s/T_VEL_GUN_Works_%s.png" % (folder, s)).convert("RGB")) for s in ("BC", "N", "ORM")]
        print(folder)
        for name, k in reg.items():
            print("  %-14s %6d texels  %s" % (name, k.sum(), measure(*(q[k] for q in im))))
