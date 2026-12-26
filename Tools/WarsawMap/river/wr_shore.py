"""One surface for both sludge channels, as a distance field over the river: no sheets that overlap, one outline where the channels meet, uneven shores,
and at every crossing the sludge dries out into cracked mud with a few puddles. Reads terrain's heights, writes Saved/Warsaw/river/shore.npz (0.5 m grid)
for wr_bed.py. System Python (scipy); run by prepare.sh before Blender."""
import os
import sys

import numpy as np
from scipy import ndimage as ndi
from scipy.spatial import cKDTree

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import river_line as RL  # noqa: E402

STEP = .25
LEVEL = RL.SLUDGE_Z / 100


def sdf(wet):
    return ((ndi.distance_transform_edt(~wet) - ndi.distance_transform_edt(wet)) * STEP).astype("f4")


def opening(wet, r):
    return sdf(sdf(wet) < -r) < r


def main():
    rng = np.random.default_rng(76)
    P = np.array([p[:2] for t in "WE" for p in RL.CHANNEL[t] if abs(p[0]) <= 41500], float) / 100
    xs, ys = np.arange(-400, 400.01, STEP), np.arange(np.floor(P[:, 1].min()) - 16, np.ceil(P[:, 1].max()) + 16.01, STEP)
    X, Y = [a.astype("f4") for a in np.meshgrid(xs, ys, indexing="ij")]

    def noise(metres):                                                       # 0..1, blobs of about this size
        a = ndi.gaussian_filter(rng.standard_normal(X.shape, dtype="f4"), metres / STEP / 4)
        return np.clip(.5 + a / (4 * a.std()), 0, 1)
    land = np.empty_like(X)
    away = np.empty_like(X)
    tree = cKDTree(P)
    for i in range(0, len(xs), 200):
        land[i:i + 200] = RL.ground_z(X[i:i + 200] * 100., Y[i:i + 200] * 100.) / 100
        away[i:i + 200] = tree.query(np.stack([X[i:i + 200].ravel(), Y[i:i + 200].ravel()], 1), distance_upper_bound=60)[0].reshape(land[i:i + 200].shape)
    near = np.zeros_like(X)
    for c in RL.CROSS.values():
        dx, dy = X - c["at"][0] / 100, Y - c["at"][1] / 100
        u, v = dx * c["dir"][0] + dy * c["dir"][1], abs(-dx * c["dir"][1] + dy * c["dir"][0])
        near = np.maximum(near, np.clip(1 - (v - c["width"] / 200) / 17, 0, 1) * (abs(u) < 22))
    d = sdf(opening((land < LEVEL) & ((away < 16) | (abs(X) > 325)), 2.0))
    field = np.maximum(d, -3) + .2 + 1.6 * noise(9) ** 1.6 + near ** .6 * 14.0 * (.65 * noise(7) + .35 * noise(3) - .5) + 4.8 * near
    d = ndi.gaussian_filter(sdf(opening(field < 0, .45)), 1.5)
    dull = np.clip((noise(7) - .60) / .25, 0, 1)                             # skins that have dried on the open sludge
    k = int(round(.5 / STEP))
    np.savez_compressed(RL.ROOT + "Saved/Warsaw/river/shore.npz", x=xs[::k], y=ys[::k], d=d[::k, ::k], land=land[::k, ::k], dull=dull[::k, ::k].astype("f4"))
    print("shore", d[::k, ::k].shape, "sludge %.0f m2" % ((d < 0).sum() * STEP ** 2))


if __name__ == "__main__":
    main()
