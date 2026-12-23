"""preview.py <out.jpg> [mesh...]: soldier meshes in reference pose with the bands from bands.py painted on.
Front, left side, back and top of head and arms; ruler in cm. Also prints how much of each band lies on which part."""
import json
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bands

DATA = "D:/UE5Projects/RTS_Survival/Saved/InfantryTeamBands/"
SCALE = 3.2


def load(name):
    d = json.load(open(DATA + "meshes/%s.json" % name))
    v, f = np.array(d["v"], float), np.array(d["f"])
    head = [b[1] for b in d["bones"] if b[0].lower() == "head"]
    h = np.array([sum(w for b, w in ws if b in head) for ws in d["w"]])
    return d, v, f, h, {b[0].lower(): np.array(b[3]) for b in d["bones"]}


def samples(v, f, h, mat, n=700000, zmin=95):
    keep = v[f][:, :, 2].max(1) > zmin
    f, mat = f[keep], np.array(mat)[keep]
    t = v[f]
    nrm = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    a = np.linalg.norm(nrm, axis=1)
    rng = np.random.default_rng(0)
    k = rng.choice(len(f), n, p=a / a.sum())
    r = rng.random((n, 2))
    r = np.where(r.sum(1, keepdims=True) > 1, 1 - r, r)
    w = np.c_[1 - r.sum(1), r]
    return (t[k] * w[:, :, None]).sum(1), nrm[k] / (a[k, None] + 1e-9), (h[f][k] * w).sum(1), mat[k]


def view(p, n, col, axis_u, axis_z, depth, box):
    (u0, u1), (z0, z1) = box
    w, h = int((u1 - u0) * SCALE), int((z1 - z0) * SCALE)
    u, z = ((p @ axis_u - u0) * SCALE).astype(int), ((z1 - p @ axis_z) * SCALE).astype(int)
    ok = (u >= 0) & (u < w) & (z >= 0) & (z < h)
    order = np.argsort((p @ depth)[ok])
    img = np.full((h, w, 3), 24, np.uint8)
    light = 0.35 + 0.65 * abs(n @ np.array([0.45, 0.5, 0.74]))
    c = np.clip(col * light[:, None], 0, 255).astype(np.uint8)
    img[z[ok][order], u[ok][order]] = c[ok][order]
    return Image.fromarray(img)


if __name__ == "__main__":
    names = sys.argv[2:] or list(bands.MESHES)
    X, Y, Z = np.eye(3)
    font = ImageFont.truetype("arial.ttf", 13)
    rows = []
    for name in names:
        d, v, f, h, b = load(name)
        p, n, hw, mat = samples(v, f, h, d["mat"])
        arm, helmet = bands.masks(name, p)
        base = np.where(hw[:, None] > .5, [150, 170, 190], np.where(mat[:, None] > 0, [120, 150, 110], [170, 155, 130])).astype(float)
        col = np.where((arm | helmet)[:, None], [235, 40, 40], base)
        q = bands.MESHES[name]
        print("%-28s arm %5d  helmet %5d  helmet not head-skinned %4.1f%%  slots under arm %s helmet %s" % (
            name, arm.sum(), helmet.sum(), 100 * (hw[helmet] < .5).mean() if helmet.any() else 0,
            dict(zip(*np.unique(mat[arm], return_counts=True))), dict(zip(*np.unique(mat[helmet], return_counts=True)))))
        z1 = min(v[:, 2].max() + 4, 215)
        ims = [view(p, n, col, -X, Z, Y, ((-48, 48), (z1 - 82, z1))), view(p, n, col, Y, Z, X, ((-34, 34), (z1 - 82, z1))),
               view(p, n, col, X, Z, -Y, ((-48, 48), (z1 - 82, z1))), view(p, n, col, X, -Y, Z, ((-34, 34), (-34, 34)))]
        row = Image.new("RGB", (sum(i.width for i in ims) + 15 + 40, max(i.height for i in ims) + 18), (24, 24, 24))
        g, x = ImageDraw.Draw(row), 40
        for i in ims:
            row.paste(i, (x, 18)); x += i.width + 5
        for z in range(int(z1 - 80) // 10 * 10 + 10, int(z1), 10):
            y = 18 + (z1 - z) * SCALE; g.line((30, y, row.width - ims[3].width, y), fill=(70, 70, 70)); g.text((2, y - 7), str(z), font=font, fill=(255, 220, 120))
        g.text((44, 1), name[:60], font=font, fill=(255, 255, 255)); rows.append(row)
    cols = 2; W, H = rows[0].width, max(r.height for r in rows)
    s = Image.new("RGB", (cols * W, -(-len(rows) // cols) * H))
    for i, r in enumerate(rows): s.paste(r, (i % cols * W, i // cols * H))
    s.save(sys.argv[1], quality=88)
