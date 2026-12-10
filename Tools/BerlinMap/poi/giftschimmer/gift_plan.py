"""Plan the Giftschimmer foliage on Ger_Berlin (system python; the editor step gift_place.py seats and builds it).

Owner brief (2026-12-10): sparing, NOT round every ruin; mostly where there is Radixite; and plenty in a wide ring round
the middle (ground-zero) crater, not close to it.
  - Radixite sites: the live Resource_Radixite_* actors (gift_probe.py -> berlin_probe.json) clustered into sites; a
    patchy band from the outermost crystal + 4 m out to + 24 m.
  - Crater ring: 60-125 m from the crater centre (bowl edge ~43 m), drifts, densest round 85-95 m.
  - Never on carriageways, rail, river, sinkholes, ruin cores or landmark pads (terrain masks, 1 m grid); the editor
    step also drops any point whose trace does not hit the landscape (ruins, rubble, props, crater dishes).
Writes Saved/GroundFoliage/giftschimmer/berlin_plan.json + plan_preview.png.
    python gift_plan.py
"""
import json
import math
import os

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

OUT = "D:/UE5Projects/RTS_Survival/Saved/GroundFoliage/giftschimmer/"
TER = "D:/UE5Projects/RTS_Survival/Saved/Berlin/terrain/"
CRATER = (-2167.0, -3000.0)
RING = (6000.0, 12500.0)  # cm
CORNER, Q, N = -59850.0, 100.0, 1198
ROLES = ("Fireweed", "Mugwort", "Grass", "Rosette")
# instances per m2 at full patch strength (patchiness thins this a lot)
# First in-map check (2026-12-10): at ~0.5 grass/m2 a game-camera frame showed single specks 2-3 m apart; the set only
# reads as clumps (concepts: thousands of tufts per frame), so growth is dense inside clumps and absent between them.
DENS = {"Fireweed": 0.14, "Mugwort": 0.10, "Grass": 3.2, "Rosette": 0.2}
SITE_SCALE = 0.55   # Radixite sites: sparser than the crater ring


def value_noise(n, cell, seed):
    rng = np.random.RandomState(seed)
    g = rng.rand(n // cell + 3, n // cell + 3).astype(np.float32)
    return ndimage.zoom(g, cell, order=3)[:n, :n]


def fbm(n, cell, seed):
    a = value_noise(n, cell, seed) * 0.6 + value_noise(n, max(2, cell // 2), seed + 1) * 0.3 + \
        value_noise(n, max(2, cell // 4), seed + 2) * 0.1
    return (a - a.min()) / (a.max() - a.min())


def sstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def sites():
    rows = json.load(open(OUT + "berlin_probe.json"))
    pts = np.array([(r["x"], r["y"]) for r in rows if r["cls"].startswith("Resource_Radixite")], float)
    lab = -np.ones(len(pts), int)
    k = 0
    for i in range(len(pts)):  # single-link clustering at 30 m
        if lab[i] >= 0:
            continue
        stack, lab[i] = [i], k
        while stack:
            j = stack.pop()
            near = np.nonzero((np.hypot(*(pts - pts[j]).T) < 3000) & (lab < 0))[0]
            lab[near] = k
            stack.extend(near.tolist())
        k += 1
    out = []
    for s in range(k):
        p = pts[lab == s]
        c = p.mean(0)
        out.append(dict(c=c.tolist(), r=float(np.hypot(*(p - c).T).max()) + 300.0, n=int(len(p))))
    return out


def main():
    m = np.load(TER + "Ger_Berlin_masks.npz")
    bad = m["carriageway"] | m["rail"] | m["river"] | m["sinkhole"] | m["ruin_core"] | m["bridge"] | m["landmark_pad"]
    bad = ndimage.binary_dilation(bad, iterations=2)
    ix = np.arange(N) * Q + CORNER
    X, Y = np.meshgrid(ix, ix)  # [iy, ix]; landscape row = y
    d_cr = np.hypot(X - CRATER[0], Y - CRATER[1])
    patch = fbm(N, 40, 11)  # 40 m drifts
    clump = fbm(N, 12, 23)  # 12 m clumps inside them
    ring = sstep(RING[0], RING[0] + 1800, d_cr) * (1 - sstep(RING[1] - 2500, RING[1], d_cr))
    ring *= 0.55 + 0.45 * np.exp(-((d_cr - 9000) / 2600) ** 2)
    strength = ring * sstep(0.22, 0.52, patch)  # plenty: most of the ring grows, in drifts
    S = sites()
    for s in S:
        cx, cy = s["c"]
        d = np.hypot(X - cx, Y - cy) - s["r"]
        band = sstep(200, 800, d) * (1 - sstep(1500, 2400, d))
        strength = np.maximum(strength, SITE_SCALE * band * sstep(0.3, 0.6, patch * 0.6 + clump * 0.4))
    # do not stack on the crater ring where a site sits inside it: max() above already does that
    strength[bad] = 0
    strength[d_cr < 5500] = 0  # owner: not close to the crater, also where a Radixite site sits by its rim
    rng = np.random.RandomState(7)
    inst = {r: [] for r in ROLES}
    for role in ROLES:
        clumpy = 0.15 + 1.85 * sstep(0.38, 0.72, clump)  # dense clumps, thin between
        lam = strength * DENS[role] * clumpy  # per m2 (one cell = 1 m2)
        cnt = rng.poisson(lam)
        iy, ixx = np.nonzero(cnt)
        for a, b in zip(iy, ixx):
            for _ in range(cnt[a, b]):
                x = X[a, b] + rng.uniform(-50, 50)
                y = Y[a, b] + rng.uniform(-50, 50)
                inst[role].append([round(float(x), 1), round(float(y), 1), round(float(rng.uniform(0, 360)), 1),
                                   round(float(rng.uniform(0.8, 1.2)), 3)])
    # which area each instance belongs to (one actor per area so the owner can delete an area)
    def area_of(x, y):
        best, name = 1e18, "Crater"
        for i, s in enumerate(S):
            d = math.hypot(x - s["c"][0], y - s["c"][1]) - s["r"]
            if d < 2600 and d < best:
                best, name = d, f"Site{i:02d}"
        return name
    plan = {"sites": S, "crater": CRATER, "ring": RING, "areas": {}}
    for role, lst in inst.items():
        for x, y, yaw, s in lst:
            plan["areas"].setdefault(area_of(x, y), {r: [] for r in ROLES})[role].append([x, y, yaw, s])
    json.dump(plan, open(OUT + "berlin_plan.json", "w"))
    tot = {r: len(v) for r, v in inst.items()}
    print("sites", len(S), [(round(s["c"][0]), round(s["c"][1]), round(s["r"]), s["n"]) for s in S])
    print("instances", tot, "areas", {k: sum(len(v) for v in a.values()) for k, a in plan["areas"].items()})
    # preview on the terrain preview (1 px = 1 m, row = y)
    pv = Image.open(TER + "preview.png").convert("RGB")
    dr = ImageDraw.Draw(pv)
    col = {"Fireweed": (255, 60, 220), "Mugwort": (255, 200, 0), "Grass": (60, 255, 60), "Rosette": (0, 200, 255)}
    for role in ("Grass", "Rosette", "Mugwort", "Fireweed"):
        for x, y, *_ in inst[role]:
            px, py = (x - CORNER) / Q, (y - CORNER) / Q
            dr.point((px, py), fill=col[role])
    for s in S:
        px, py = (s["c"][0] - CORNER) / Q, (s["c"][1] - CORNER) / Q
        dr.ellipse([px - s["r"] / Q, py - s["r"] / Q, px + s["r"] / Q, py + s["r"] / Q], outline=(255, 140, 0))
    cx, cy = (CRATER[0] - CORNER) / Q, (CRATER[1] - CORNER) / Q
    for r in (4300, RING[0], RING[1]):
        dr.ellipse([cx - r / Q, cy - r / Q, cx + r / Q, cy + r / Q], outline=(255, 255, 255))
    pv.save(OUT + "plan_preview.png")


if __name__ == "__main__":
    main()
