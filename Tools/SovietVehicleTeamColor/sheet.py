"""Check sheet without Unreal: every mesh of placements.json from above and from the front left, chevron in blue.
sheet.py [regex] -> Saved/SovietVehicleTeamColor/sheet_<n>.png"""
import json, re, sys
import numpy as np, cv2
from concurrent.futures import ProcessPoolExecutor
import placements as P
K = ["HullFrontTipX", "HullRearTipX", "CentreY", "HullArm", "HullMinZ", "TurretTipX", "TurretArm", "TurretTopZ", "BoxMinX", "BoxMaxX", "BoxMinZ", "BoxHalfWidth"]
S = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))


def chevron(p, n, d):
    """The same rule as MF_TeamColor_GuardsChevron, without the wear."""
    v = {k: d.get(k, 0.) for k in K}; y = abs(p[:, 1] - v["CentreY"]); x, z = p[:, 0], p[:, 2]
    box = (v["BoxMaxX"] > v["BoxMinX"]) & (x > v["BoxMinX"]) & (x < v["BoxMaxX"]) & (z > v["BoxMinZ"]) & (abs(p[:, 1]) < v["BoxHalfWidth"])
    m = np.zeros(len(p))
    def arm(f, w, gap, thin): return np.maximum(np.minimum(f, w - f), np.minimum(f - w - gap, w + gap + thin - f)) > 0
    if v["HullArm"] > 0:
        for tip in (v["HullFrontTipX"], v["HullRearTipX"]):
            m = np.maximum(m, arm(tip - .85 * y - x, v["HullArm"], 4, 2) * (n[:, 2] > .42) * (z > v["HullMinZ"]) * ~box)
    if v["TurretArm"] > 0:
        f = v["TurretTipX"] - y - x - .55 * np.maximum(v["TurretTopZ"] - z, 0) * (1 - S(.7, .8, n[:, 2]))
        m = np.maximum(m, arm(f, v["TurretArm"], 4.5, 2.5) * ~((n[:, 0] < 0) & (abs(n[:, 0]) > .8)) * (box if v["BoxMaxX"] > v["BoxMinX"] else 1))
    return m


def draw(a):
    mesh, d, size = a; name = mesh.split(".")[-1]; s, t, n, w = P.load(name); r = np.random.default_rng(1)
    N = 300000; i = r.choice(len(t), N, p=w / w.sum()); u = r.random((N, 2)); u[u.sum(1) > 1] = 1 - u[u.sum(1) > 1]
    p = t[i, 0] + u[:, :1] * (t[i, 1] - t[i, 0]) + u[:, 1:] * (t[i, 2] - t[i, 0]); q = n[i]; m = chevron(p, q, d)
    out = []
    for yaw, pit in ((0, 90), (35, 35)):
        c, e = np.radians(yaw), np.radians(pit)
        dirv = np.array([np.cos(e) * np.cos(c), np.cos(e) * np.sin(c), np.sin(e)]); right = np.array([-np.sin(c), np.cos(c), 0]) if pit < 90 else np.array([0, 1., 0])
        up = np.cross(dirv, right); X, Y, D = p @ right, -(p @ up), p @ dirv
        if pit == 90: X, Y = p[:, 0], p[:, 1]
        k = (size - 24) / max(np.ptp(X), np.ptp(Y)); ix = ((X - (X.max() + X.min()) / 2) * k + size / 2).astype(int); iy = ((Y - (Y.max() + Y.min()) / 2) * k + size / 2).astype(int)
        o = np.argsort(D); im = np.full((size, size, 3), 235, np.float32)
        sh = .35 + .65 * np.clip(q @ np.array([.3, -.45, .84]), 0, 1); col = np.where(m[:, None] > 0, [230., 90, 30], [150., 165, 150]) * sh[:, None]
        im[iy[o], ix[o]] = col[o]; out.append(cv2.medianBlur(im.astype(np.uint8), 3))
    im = np.hstack(out); cv2.putText(im, name[:52], (6, 14), 0, .42, (0, 0, 0), 1, cv2.LINE_AA); return im


if __name__ == "__main__":
    D = json.load(open(P.W + "placements.json")); rx = sys.argv[1] if len(sys.argv) > 1 else "."
    jobs = [(m, d, 300) for m, d in sorted(D.items(), key=lambda t: ("Turret" in t[0].split(".")[-1], t[0].split(".")[-1])) if re.search(rx, m.split(".")[-1])]
    with ProcessPoolExecutor(3) as e: ims = list(e.map(draw, jobs))
    for k in range(0, len(ims), 18):
        c = ims[k:k + 18]; c += [np.full_like(c[0], 255)] * (-len(c) % 3)
        cv2.imwrite(P.W + "sheet_%d.png" % (k // 18), np.vstack([np.hstack(c[i:i + 3]) for i in range(0, len(c), 3)]))
    print(len(ims), "meshes")
