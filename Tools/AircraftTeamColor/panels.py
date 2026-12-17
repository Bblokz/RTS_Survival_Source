"""Panel segmentation in UV space: panel lines (normal-map high-pass, plus the AO channel where the packed texture has
one) split the used texels into panels; each panel gets 3D stats from the twcamo bake (per texel position/normal).
python panels.py [Aircraft...] -> features/panels/<Aircraft>.png (random colour per panel) and parts/<A>/panels.npz"""
import os
import sys

import numpy as np
from PIL import Image
from scipy import ndimage

import aircraft as ac

N = ac.tw.N


def at_n(a):
    """resample a HxW(xC) float array to the bake grid"""
    if a.shape[0] == N:
        return a
    if a.ndim == 2:
        return np.asarray(Image.fromarray(a.astype(np.float32), "F").resize((N, N), Image.BILINEAR))
    return np.stack([at_n(a[..., c]) for c in range(a.shape[2])], 2)


def load(name):
    mesh, dif, nor, pbr, order, mat = ac.FRAMES[name]
    d = at_n(ac.tex(dif))
    n = at_n(ac.tex(nor))
    metal = np.zeros((N, N), np.float32)
    ao = None
    if pbr:
        p = at_n(ac.tex(pbr, "RGBA"))
        metal = p[..., order[0]]
        ao = p[..., order[2]] if order[2] is not None else None
    bake = np.load(os.path.join(ac.tw.folder(name), "maps.npz"))
    return d, n, metal, ao, bake


def line_map(n, ao, used, metal=None):
    nxy = n[..., :2] * 2 - 1
    hp = np.zeros(n.shape[:2], np.float32)
    for c in range(2):
        hp += np.abs(nxy[..., c] - ndimage.gaussian_filter(nxy[..., c], 2.5))
    score = hp / (np.percentile(hp[used], 99) + 1e-6)
    if ao is not None:
        aoh = np.clip(ndimage.gaussian_filter(ao, 2.5) - ao, 0, None)
        score = np.maximum(score, aoh / (np.percentile(aoh[used], 99) + 1e-6))
    if metal is not None:
        mh = np.abs(metal - ndimage.gaussian_filter(metal, 2.5))
        score = np.maximum(score, mh / (np.percentile(mh[used], 99) + 1e-6))
    return score


# aircraft whose metallic texture is a panel-line map (Pe-8: grey panel lines, no real bare metal)
METAL_LINES = {"Pe8"}


def segment(name, line_pct=88, min_texels=300):
    d, n, metal, ao, bake = load(name)
    used = bake["used"]
    score = line_map(n, ao, used, metal if name in METAL_LINES else None)
    lines = score > np.percentile(score[used], line_pct)
    lines = ndimage.binary_dilation(lines, iterations=1)
    labels, count = ndimage.label(used & ~lines)
    sizes = ndimage.sum(np.ones_like(labels), labels, np.arange(count + 1))
    small = sizes < min_texels
    labels[small[labels]] = 0
    # give line/small texels to the nearest panel so panels tile the paint
    _, idx = ndimage.distance_transform_edt(labels == 0, return_indices=True)
    full = labels[idx[0], idx[1]]
    full[~used] = 0
    np.savez_compressed(os.path.join(ac.tw.folder(name), "panels.npz"), labels=full, lines=lines)
    keep = np.unique(full[full > 0])
    rng = np.random.default_rng(3)
    pal = rng.uniform(0.2, 1.0, (full.max() + 1, 3)).astype(np.float32)
    img = pal[full] * 0.75 + d * 0.25
    img[lines & used] *= 0.4
    img[~used] = 0.1
    os.makedirs(ac.WORK + "/features/panels", exist_ok=True)
    Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8)).save(ac.WORK + "/features/panels/%s.png" % name)
    print(name, "panels", len(keep), "line share %.3f" % (lines[used].mean()))


if __name__ == "__main__":
    for name in (sys.argv[1:] or ac.FRAMES):
        segment(name)
