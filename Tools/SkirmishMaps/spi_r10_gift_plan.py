"""r10 (owner 2026-12-10): a little Giftschimmer (Radixite-mutated ruin foliage) on SK_Spreeinsel, mostly round the
Radixite fields. Offline planner; spi_r10_gift_place.py seats + builds it in the editor.

Owner brief: "a few ... not too much, like a little bit, especially around the Radixite areas".
  - Radixite: a patchy band 3.5-17 m beyond the edge of every Resource_Radixite_* crystal (none closer, so the crystals
    keep reading as the resource);
  - ruins: a thin wall-foot ring (0.3-3 m out) round a few pieces only: half of those within 45 m of a crystal, 1 in 9
    elsewhere. Fireweed / mugwort only at the wall feet and the inner Radixite band; grass in clumps; rosettes filler;
  - never on lanes, rails, the canal, captures or the HQ pads; the editor step drops points whose trace misses the
    landscape (ruin pads, rubble, props);
  - 180 degree symmetry: planned on the y < 0 half of the landscape grid and turned for the other half (the grid maps
    i -> 819 - i exactly). Ruins are picked per twin pair.
Reads r9/dump.json + r9/heights.r16 (terrain unchanged since r8). Writes r10/plan.json + r10/plan_r10.png.
"""
import json
import math
import random
import sys

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps")
import spi_terrain_gen as T  # noqa: E402

ROOT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Spreeinsel/"
R10 = ROOT + "r10/"
CORNER, N = -40950.0, 820
ROLES = ("Fireweed", "Mugwort", "Grass", "Rosette")
DENS = {"Fireweed": 0.14, "Mugwort": 0.10, "Grass": 3.2, "Rosette": 0.2}    # per m2 at full strength (Ger_Berlin)
SITE = 0.55
RUIN = 0.45
P_RUIN_NEAR, P_RUIN_FAR = 0.5, 1.0 / 9.0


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


def symm(a):
    """Make a grid field point-symmetric (the y < 0 half wins)."""
    return a  # fields are only sampled on the canonical half; instances are turned


def polyline_cells(pts, step=50.0):
    out = []
    for (ax, ay), (bx, by) in zip(pts[:-1], pts[1:]):
        L = math.hypot(bx - ax, by - ay)
        n = max(1, int(L / step))
        for k in range(n + 1):
            x, y = ax + (bx - ax) * k / n, ay + (by - ay) * k / n
            i, j = int(round((x - CORNER) / 100.0)), int(round((y - CORNER) / 100.0))
            if 0 <= i < N and 0 <= j < N:
                out.append((j, i))
    return out


def dist_to(cells):
    m = np.ones((N, N), bool)
    for j, i in cells:
        m[j, i] = False
    return ndimage.distance_transform_edt(m) * 100.0          # cm


def main():
    d = json.load(open(ROOT + "r9/dump.json"))
    acts, lanes = d["actors"], d["lanes"]
    lay = json.load(open(ROOT + "terrain/SPI_layout.json"))
    h = np.fromfile(ROOT + "r9/heights.r16", np.uint16).astype(np.float64)
    Z = ((h - 32768.0) * 100.0 / 128.0).reshape(N, N)            # [j (y), i (x)]
    ix = CORNER + np.arange(N) * 100.0
    X, Y = np.meshgrid(ix, ix)                                   # X[j, i] = x, Y[j, i] = y

    # ---------------------------------------------------------------- keep-outs
    bad = ndimage.binary_dilation(Z < -60.0, iterations=2)
    bad |= (np.abs(X) > 29500) | (np.abs(Y) > 29500)
    for w in sorted(set(ln["width"] for ln in lanes)):
        cells = [c for ln in lanes if ln["width"] == w for c in polyline_cells(ln["pts"])]
        sett = any("Sett" in ln["cls"] for ln in lanes if ln["width"] == w)
        bad |= dist_to(cells) < w / 2.0 + (80.0 if sett else 30.0)
    rails = lay["rail_lines"] + lay["mine_rails"] + lay["depot_tracks"]
    for k in ("s", "n"):
        th = lay["depot_throat"].get(k, {})
        if "lead" in th:
            rails.append([q[:2] for q in th["lead"]])
    bad |= dist_to([c for p in rails for c in polyline_cells(p)]) < 280.0
    for f in lay["features"]:
        if f["points"] and f["kind"] in ("capture", "player_start"):
            x, y = f["points"][0]
            bad |= np.hypot(X - x, Y - y) < (1300.0 if f["kind"] == "capture" else 2600.0)

    # ---------------------------------------------------------------- Radixite band
    crystals = [(a["x"], a["y"], max(a["bc"][3], a["bc"][4])) for a in acts if a["cls"].startswith("Resource_Radixite")]
    edge = np.full((N, N), 1e9)
    for x, y, r in crystals:
        edge = np.minimum(edge, np.hypot(X - x, Y - y) - r)
    bad |= edge < 350.0
    patch, clump = fbm(N, 40, 11), fbm(N, 12, 23)
    band = sstep(350.0, 800.0, edge) * (1.0 - sstep(1100.0, 1700.0, edge))
    site = SITE * band * sstep(0.3, 0.6, patch * 0.6 + clump * 0.4)
    site_inner = site * (1.0 - sstep(700.0, 1100.0, edge))         # tall plants hug the crystals' side

    # ---------------------------------------------------------------- ruin wall feet (a few pieces)
    rng = random.Random(1010)
    ruins = []
    for a in acts:
        if not a["cls"].startswith("BP_BerlinRuin_"):
            continue
        piece = a["cls"][len("BP_BerlinRuin_"):-2]
        dims = T.KIT.get(piece) or T.B_DIMS.get(piece)
        if dims and piece != "B8_DebrisBed" and a["y"] < 0 and abs(a["x"]) < 29500 and abs(a["y"]) < 29500:
            ruins.append((a, dims))
    ruins.sort(key=lambda r: (round(r[0]["x"]), round(r[0]["y"])))
    near_c = lambda x, y: min(math.hypot(x - cx, y - cy) - cr for cx, cy, cr in crystals) < 4500.0
    picked = [(a, dims) for a, dims in ruins if rng.random() < (P_RUIN_NEAR if near_c(a["x"], a["y"]) else P_RUIN_FAR)]
    wall = np.full((N, N), 1e9)
    for a, (hx, hy, ox, oy) in picked:
        ca, sa = math.cos(math.radians(a["yaw"])), math.sin(math.radians(a["yaw"]))
        cx, cy = a["x"] + ox * ca - oy * sa, a["y"] + ox * sa + oy * ca
        j0, j1 = int((cy - CORNER - 2500) / 100), int((cy - CORNER + 2500) / 100)
        i0, i1 = int((cx - CORNER - 2500) / 100), int((cx - CORNER + 2500) / 100)
        sx, sy = X[j0:j1, i0:i1] - cx, Y[j0:j1, i0:i1] - cy
        lx, ly = np.abs(sx * ca + sy * sa) - hx, np.abs(-sx * sa + sy * ca) - hy
        dd = np.hypot(np.maximum(lx, 0), np.maximum(ly, 0)) + np.minimum(np.maximum(lx, ly), 0)
        wall[j0:j1, i0:i1] = np.minimum(wall[j0:j1, i0:i1], dd)
    ring = sstep(0.0, 60.0, wall) * (1.0 - sstep(180.0, 320.0, wall))
    ruin = RUIN * ring * (0.35 + 0.65 * sstep(0.3, 0.6, clump))
    ruin_feet = ruin * (1.0 - sstep(60.0, 160.0, wall))

    strength = {"Grass": np.maximum(site, ruin), "Rosette": np.maximum(site, ruin),
                "Fireweed": np.maximum(site_inner, ruin_feet), "Mugwort": np.maximum(site_inner, ruin_feet)}
    canon = (Y < 0.0)
    for k in strength:
        strength[k] = np.where(bad | ~canon, 0.0, strength[k])

    # ---------------------------------------------------------------- instances (canonical half, then turned)
    nrng = np.random.RandomState(10)
    inst = {r: [] for r in ROLES}
    clumpy = 0.15 + 1.85 * sstep(0.38, 0.72, clump)
    for role in ROLES:
        cnt = nrng.poisson(strength[role] * DENS[role] * clumpy)
        jj, ii = np.nonzero(cnt)
        for j, i in zip(jj, ii):
            for _ in range(cnt[j, i]):
                x, y = X[j, i] + nrng.uniform(-50, 50), Y[j, i] + nrng.uniform(-50, 50)
                yaw, s = nrng.uniform(0, 360), nrng.uniform(0.8, 1.2)
                inst[role].append([round(x, 1), round(y, 1), round(yaw, 1), round(s, 3)])
    # areas: one holder per Radixite field (twins as _s / _n) + one for the ruin rings per half
    fields = {}
    for a in acts:
        if a["cls"].startswith("Resource_Radixite"):
            key = a["label"][len("SPI_Res_"):].rsplit("_", 1)[0]          # e.g. home_rdx_s
            fields.setdefault(key, []).append((a["x"], a["y"]))
    fc = {k: (sum(p[0] for p in v) / len(v), sum(p[1] for p in v) / len(v)) for k, v in fields.items()}

    def area_of(x, y):
        best, name = 2600.0, None
        for k, (cx, cy) in fc.items():
            dd = math.hypot(x - cx, y - cy)
            if dd < best:
                best, name = dd, k
        return name or ("Ruins_s" if (x < 0 or (x == 0 and y < 0)) else "Ruins_n")
    areas = {}
    for role, lst in inst.items():
        for x, y, yaw, s in lst:
            for e in ([x, y, yaw, s], [-x, -y, (yaw + 180.0) % 360.0, s]):
                areas.setdefault(area_of(e[0], e[1]), {r: [] for r in ROLES})[role].append(
                    [round(e[0], 1), round(e[1], 1), round(e[2], 1), e[3]])
    plan = {"areas": areas, "picked_ruins": len(picked) * 2, "crystals": len(crystals)}
    json.dump(plan, open(R10 + "plan.json", "w"))
    tot = {r: 2 * len(v) for r, v in inst.items()}
    print("picked ruins (both halves)", 2 * len(picked), "of", 2 * len(ruins))
    print("instances", tot, sum(tot.values()))
    print("areas", {k: sum(len(v) for v in a.values()) for k, a in sorted(areas.items())})

    # ---------------------------------------------------------------- plot (north up, east right, 1 px = 50 cm)
    S = 0.02
    img = Image.new("RGB", (1200, 1200), (38, 38, 38))
    dr = ImageDraw.Draw(img)

    def px(x, y):
        return (y + 30000.0) * S, (30000.0 - x) * S
    for j in range(0, N, 3):
        for i in range(0, N, 3):
            if Z[j, i] < -60 and abs(X[j, i]) < 30000 and abs(Y[j, i]) < 30000:
                u, v = px(X[j, i], Y[j, i])
                dr.rectangle([u - 3, v - 3, u + 3, v + 3], fill=(30, 60, 90))
    for ln in lanes:
        dr.line([px(x, y) for x, y in ln["pts"]], fill=(110, 110, 110), width=max(1, int(ln["width"] * S)))
    col = {"Fireweed": (255, 60, 220), "Mugwort": (255, 200, 0), "Grass": (80, 230, 80), "Rosette": (0, 200, 255)}
    for role in ("Grass", "Rosette", "Mugwort", "Fireweed"):
        for a in areas.values():
            for x, y, *_ in a[role]:
                dr.point(px(x, y), fill=col[role])
    for x, y, r in crystals:
        u, v = px(x, y)
        dr.ellipse([u - 4, v - 4, u + 4, v + 4], outline=(255, 170, 0), width=2)
    img.save(R10 + "plan_r10.png")


if __name__ == "__main__":
    main()
