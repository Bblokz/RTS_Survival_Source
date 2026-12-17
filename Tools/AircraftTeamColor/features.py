"""Writes per-aircraft feature textures (Saved/AircraftTeamColor/features/<set>/<Aircraft>.png) to render in 3D:
metal = metallic channel, ndetail = normal-map detail (panel lines, rivets, bevels), red = existing red paint key,
and stats per aircraft."""
import json
import os

import numpy as np
from PIL import Image
from scipy import ndimage

import aircraft as ac

OUT = ac.WORK + "/features"


def maps(name):
    mesh, dif, nor, pbr, order, mat = ac.FRAMES[name]
    d = ac.tex(dif)
    n = ac.tex(nor)
    if n.shape[:2] != d.shape[:2]:
        n = np.asarray(Image.fromarray((n * 255).astype(np.uint8)).resize(d.shape[1::-1], Image.BILINEAR)) / 255.0
    nx, ny = n[..., 0] * 2 - 1, n[..., 1] * 2 - 1
    tilt = np.sqrt(np.clip(nx * nx + ny * ny, 0, 1))  # 0 = flat
    metal = np.zeros(d.shape[:2], np.float32)
    rough = ao = None
    if pbr:
        p = ac.tex(pbr, "RGBA")
        if p.shape[:2] != d.shape[:2]:
            p = np.asarray(Image.fromarray((p * 255).astype(np.uint8)).resize(d.shape[1::-1], Image.BILINEAR)) / 255.0
        metal = p[..., order[0]]
        rough = p[..., order[1]] if order[1] is not None else None
        ao = p[..., order[2]] if order[2] is not None else None
    mx, mn = d.max(2), d.min(2)
    chroma = mx - mn
    s = d.sum(2) + 1e-4
    red = (d[..., 0] > d[..., 1] * 1.8) & (d[..., 0] > d[..., 2] * 1.6) & (chroma > 0.15)
    return dict(d=d, tilt=tilt, metal=metal, rough=rough, ao=ao, red=red, chroma=chroma)


def heat(x, colour=(1.0, 0.85, 0.2), base=None):
    base = np.full(x.shape + (3,), 0.55, np.float32) if base is None else base * 0.55 + 0.12
    return base * (1 - x[..., None]) + np.asarray(colour) * x[..., None]


if __name__ == "__main__":
    stats = {}
    for name in ac.FRAMES:
        m = maps(name)
        used = np.load(os.path.join(ac.tw.folder(name), "maps.npz"))["used"]
        if used.shape != m["metal"].shape:
            used = np.asarray(Image.fromarray(used.astype(np.uint8) * 255).resize(m["metal"].shape[::-1])) > 127
        g = m["d"].mean(2)
        ndet = np.clip(m["tilt"] * 6, 0, 1)
        sets = {"metal": heat(m["metal"], (0.2, 0.9, 1.0), m["d"]),
                "ndetail": heat(ndet, (1.0, 0.2, 0.9), m["d"]),
                "red": heat(m["red"].astype(np.float32), (0.1, 1.0, 0.2), m["d"])}
        if m["ao"] is not None:
            sets["ao"] = np.repeat(m["ao"][..., None], 3, 2)
        if m["rough"] is not None:
            sets["rough"] = np.repeat(m["rough"][..., None], 3, 2)
        for k, img in sets.items():
            os.makedirs(OUT + "/" + k, exist_ok=True)
            Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8)).save(OUT + "/%s/%s.png" % (k, name))
        st = {"metal>0.5": float((m["metal"][used] > 0.5).mean()), "metal_mean": float(m["metal"][used].mean()),
              "ndetail>0.3": float((ndet[used] > 0.3).mean()), "red": float(m["red"][used].mean())}
        stats[name] = {k: round(v, 3) for k, v in st.items()}
        print(name, stats[name])
    json.dump(stats, open(OUT + "/stats.json", "w"), indent=1)
