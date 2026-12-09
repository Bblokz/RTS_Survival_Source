"""Offline terrain for Field_BerlinKanal rounds 6-13 (see bku_r6.py): rubble mounds that ground the ruins, plus the
round's own terrain features. Always rebuilt from the pre-round-6 baseline (r6/pre_r6_*.raw), so it is idempotent.

    python bku_r6_gen.py <scene tag> [--features r9]     # scene = r6/scene_<tag>.json from bku_r6.export_scene

Why mounds: every ruin of the Ger_Berlin kit stands on a footprint skirt (BKU_Foot_* instances) whose outer edge rises
30-40 cm in under a metre. From the game camera that step and its shadow read as a tray the ruin floats on (owner
screenshot 2026-12-08). Corner towers and heaps at block corners also hang their rubble aprons over the slope of the
2 m block pads. The skirts cannot be flattened (the ruins' aprons rest on them), so the landscape grows into them:
- inside each skirt's coverage the ground rises to 10 cm under the skirt's top surface (never through it);
- from the coverage edge and from every ruin rim cell that hangs 8-150 cm over bare ground, a 1:2 rubble slope runs
  down to the old ground (a cone dilation seeded only at the edge, so interior heap tops do not spill outward);
- roads, lanes, rails, the canal and the dams are never raised; rubble paint follows the new slopes.
Writes terrain/BKU_height.raw + terrain/BKU_layer_*.raw (what bku_map_build.step_reimport_terrain reads) and
r6/gen_<tag>.json (stats) + r6/mounds_<tag>.png (raise map).
"""
import argparse
import json
import math
import os

import numpy as np
from PIL import Image
from scipy import ndimage

SAVED = "D:/UE5Projects/RTS_Survival/Saved/FieldMaps/BerlinKanal/"
R6 = SAVED + "r6/"
TERRAIN = SAVED + "terrain/"
V = 883
LAYERS = ["BerlinRubble", "BerlinAsh", "BerlinCobble", "BerlinGlass", "BerlinScrub", "BerlinMud"]
SKIRT_UNDER = 10.0          # ground stays this far under a skirt's top
RIM_UNDER = 8.0             # ... and under a hanging ruin rim
SLOPE = 50.0                # cm per metre outward (1:2, 26.6 deg; nav limit is 44 deg)
FEATHER_STEPS = 7           # metres of outward slope at most
MAX_RAISE = 260.0


def load_heights(path):
    a = np.fromfile(path, dtype=np.uint16).reshape(V, V).astype(np.float64)
    return (a - 32768.0) * 100.0 / 128.0          # Z[j, i], j = y index, i = x index


def save_heights(Z, path):
    a = np.clip(np.round(Z * 128.0 / 100.0 + 32768.0), 0, 65535).astype(np.uint16)
    a.tofile(path)


def idx(x, y):
    return (np.asarray(y) + 44100.0) / 100.0, (np.asarray(x) + 44100.0) / 100.0      # (j, i) float


def quat_rot(q, v):
    x, y, z, w = q
    qv = np.array([x, y, z])
    t = 2.0 * np.cross(qv, v)
    return v + w * t + np.cross(qv, t)


_MESH = {}


def mesh(name):
    if name not in _MESH:
        vp, tp = R6 + "fbx/%s.v" % name, R6 + "fbx/%s.t" % name
        if not os.path.exists(tp):
            _MESH[name] = None
        else:
            _MESH[name] = (np.fromfile(vp, dtype=np.float32).reshape(-1, 3).astype(np.float64),
                           np.fromfile(tp, dtype=np.int32).reshape(-1, 3))
    return _MESH[name]


def world_tris(row):
    m = mesh(row["mesh"])
    if m is None:
        return None
    v, t = m
    w = quat_rot(row["q"], v * np.asarray(row["s"])) + np.asarray(row["t"])
    return w[t]                                    # (M, 3, 3)


def sample_tris(tris, spacing=35.0):
    """points on every triangle, at most `spacing` cm apart (barycentric lattice per triangle size class)."""
    e = np.max(np.linalg.norm(tris[:, [1, 2, 0]] - tris, axis=2), axis=1)
    k_all = np.clip(np.ceil(e / spacing).astype(int), 1, 40)
    out = []
    for k in np.unique(k_all):
        sel = tris[k_all == k]
        bc = np.array([(a / k, b / k, 1.0 - (a + b) / k) for a in range(k + 1) for b in range(k + 1 - a)])
        out.append(np.einsum("pk,tkd->tpd", bc, sel).reshape(-1, 3))
    return np.concatenate(out) if out else np.zeros((0, 3))


def splat(pts, grid, fn):
    """per landscape vertex (nearest), max or min of the points' z."""
    j, i = idx(pts[:, 0], pts[:, 1])
    j, i = np.round(j).astype(int), np.round(i).astype(int)
    ok = (j >= 0) & (j < V) & (i >= 0) & (i < V)
    j, i, z = j[ok], i[ok], pts[ok, 2]
    flat = j * V + i
    if fn == "max":
        np.maximum.at(grid.reshape(-1), flat, z)
    else:
        np.minimum.at(grid.reshape(-1), flat, z)


def dist_polyline_grid(pts):
    """distance (cm) of every landscape vertex to a polyline."""
    gx = -44100.0 + np.arange(V) * 100.0
    X, Y = np.meshgrid(gx, gx)                     # X[j, i] = x of vertex i, Y[j, i] = y of vertex j
    d = np.full((V, V), 1e9)
    p = np.asarray(pts, float)
    for a, b in zip(p[:-1], p[1:]):
        ab = b - a
        L2 = max(float(ab @ ab), 1e-6)
        t = np.clip(((X - a[0]) * ab[0] + (Y - a[1]) * ab[1]) / L2, 0.0, 1.0)
        d = np.minimum(d, np.hypot(X - (a[0] + t * ab[0]), Y - (a[1] + t * ab[1])))
    return d


PRE_R15 = False             # main() sets it while the hill and the mounds are rebuilt (see yard_r15)


def protected(skip=()):
    """vertices that must keep their height: roads, lanes, rails, canal + dams. `skip`: protect_extra name prefixes
    to leave out (a round re-applying its own bed must not see its own corridors). With PRE_R15 set it protects the
    yard as it was before round 15: the old sidings, none of the r15 corridors."""
    L = json.load(open(TERRAIN + "BKU_layout.json"))
    sidings = L.get("sidings", [])
    if PRE_R15:
        import bku_rail_yard as ry
        skip = tuple(skip) + ("r15_",)
        sidings = ry.SIDINGS_PRE_R15
    keep = np.zeros((V, V), bool)
    for p in L["paths"]:
        w = (p.get("width") or 600.0) / 2.0 + 150.0
        keep |= dist_polyline_grid(p["points"]) < w
    keep |= dist_polyline_grid(L["canal"]["axis"]) < L["canal"]["half_cm"] + 600.0
    keep |= dist_polyline_grid(L["rail_line"]) < 500.0
    for s in sidings:
        keep |= dist_polyline_grid(s) < 400.0
    r5 = json.load(open(SAVED + "r5/BKU_r5.json"))
    for lane in r5["lanes"]:
        keep |= dist_polyline_grid(lane["points"]) < lane["width"] / 2.0 + 120.0
    extra = R6 + "protect_extra.json"
    if os.path.exists(extra):
        for e in json.load(open(extra)):
            if any(str(e.get("name", "")).startswith(p) for p in skip):
                continue
            keep |= dist_polyline_grid(e["points"]) < e["half"]
    return keep


def fbm(seed, wl, octaves=3):
    rng = np.random.default_rng(seed)
    out = np.zeros((V, V))
    amp, tot = 1.0, 0.0
    for o in range(octaves):
        n = max(2, int(V / (wl / (2 ** o))) + 2)
        g = rng.standard_normal((n, n))
        out += amp * ndimage.zoom(g, V / float(n), order=3)[:V, :V]
        tot += amp
        amp *= 0.5
    return out / tot


def slope_fill(Zn, Z0, mask, steps=4):
    """no cell in `mask` more than SLOPE cm/m under a neighbour (raise only, at most MAX_RAISE over the baseline)"""
    Zf = Zn.copy()
    for _ in range(steps):
        nb = [ndimage.shift(Zf, s, order=0, mode="nearest") - SLOPE * math.hypot(*s)
              for s in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (1, -1), (-1, 1), (-1, -1))]
        Zf = np.where(mask, np.maximum(Zf, np.minimum(np.max(nb, axis=0), Z0 + MAX_RAISE)), Zf)
    return Zf


def rim_tips(Zn, Z0, scene, keep, inner, hang_cm=12.0, passes=3):
    Z = Zn.copy()
    pts = []
    for r in scene["rows"]:
        lab = r["label"]
        if not lab.startswith(("BKU_Ruin_", "BKU_R6_Row")):        # backdrop ruins too (round 8: E2_Courtyard)
            continue
        m = mesh(r["mesh"])
        if m is None:
            continue
        v, _ = m
        v = v[v[:, 2] <= v[:, 2].min() + 40.0]
        pts.append(quat_rot(r["q"], v * np.asarray(r["s"])) + np.asarray(r["t"]))
    if not pts:
        return Z, 0
    P = np.concatenate(pts)
    touched = np.zeros((V, V), bool)
    for _ in range(passes):
        j, i = idx(P[:, 0], P[:, 1])
        j0 = np.clip(np.floor(j).astype(int), 0, V - 2)
        i0 = np.clip(np.floor(i).astype(int), 0, V - 2)
        fj, fi = j - j0, i - i0
        g = (Z[j0, i0] * (1 - fi) * (1 - fj) + Z[j0, i0 + 1] * fi * (1 - fj) + Z[j0 + 1, i0] * (1 - fi) * fj
             + Z[j0 + 1, i0 + 1] * fi * fj)
        hang = P[:, 2] - g > hang_cm
        if not hang.any():
            break
        tgt = P[hang, 2] - RIM_UNDER
        for dj, di in ((0, 0), (0, 1), (1, 0), (1, 1)):
            jj, ii = j0[hang] + dj, i0[hang] + di
            ok = ~keep[jj, ii] & ~inner[jj, ii]
            jj, ii, t = jj[ok], ii[ok], np.minimum(tgt[ok], Z0[jj[ok], ii[ok]] + MAX_RAISE)
            flat = jj * V + ii
            np.maximum.at(Z.reshape(-1), flat, t)
            touched.reshape(-1)[flat] = True
    return Z, int(touched.sum())


def mounds(Z0, scene, report):
    skirt_top = np.full((V, V), -1e9)
    ruin_bot = np.full((V, V), 1e9)
    nsk = nru = 0
    for r in scene["rows"]:
        lab = r["label"]
        is_skirt = lab.startswith("BKU_Foot_") or "BerlinFoot" in r["mesh"]
        is_ruin = lab.startswith(("BKU_Ruin_", "BKU_R6_Row")) and "Backdrop" not in lab
        if not (is_skirt or is_ruin):
            continue
        tris = world_tris(r)
        if tris is None:
            continue
        pts = sample_tris(tris)
        if is_skirt:
            splat(pts, skirt_top, "max")
            nsk += 1
        else:
            splat(pts, ruin_bot, "min")
            nru += 1
    cover = skirt_top > -1e8
    cover = ndimage.binary_closing(cover, iterations=1)
    skirt_top = np.where(skirt_top > -1e8, skirt_top, ndimage.grey_dilation(skirt_top, size=3))
    inner = ndimage.binary_erosion(cover, iterations=1)
    edge = cover & ~inner
    # inside: up to 10 cm under the skirt top
    Z = Z0.copy()
    lift_in = np.where(cover & (skirt_top > -1e8), skirt_top - SKIRT_UNDER, -1e9)
    Z = np.maximum(Z, np.minimum(lift_in, Z0 + MAX_RAISE))
    # seeds: the skirt edge + hanging ruin rims over bare ground (outside coverage)
    # the 1 m landscape interpolates between cells, so a rubble-apron tip 25-50 cm past a raised cell sits over ground
    # up to 40 cm lower (round 8: B5_CornerL tips). Spread each ruin's bottom one cell outward before seeding.
    ruin_bot = ndimage.minimum_filter(ruin_bot, size=3)
    hang = (ruin_bot < 1e8) & ~cover
    gap = ruin_bot - Z0
    hang &= (gap > 8.0) & (gap < 150.0)
    seed = np.full((V, V), -1e9)
    seed[edge] = (skirt_top - SKIRT_UNDER)[edge]
    seed[hang] = np.maximum(seed[hang], (ruin_bot - RIM_UNDER)[hang])
    F = seed.copy()
    for _ in range(FEATHER_STEPS):
        nb = [ndimage.shift(F, s, order=0, mode="constant", cval=-1e9) - SLOPE * math.hypot(*s)
              for s in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (1, -1), (-1, 1), (-1, -1))]
        F = np.maximum(F, np.max(nb, axis=0))
    out = ~cover
    Zo = np.where(out, np.maximum(Z, np.minimum(F, Z0 + MAX_RAISE)), Z)
    keep = protected()
    raise_ = Zo - Z0
    # soften: rubble slopes are uneven
    n = fbm(613, 9.0)
    raise_ = np.where(raise_ > 2.0, np.maximum(0.0, raise_ + n * np.minimum(raise_, 40.0) * 0.18), 0.0)
    raise_[cover] = (Zo - Z0)[cover]                 # never jitter under a skirt (could poke through)
    raise_[hang] = np.maximum(raise_[hang], np.minimum((ruin_bot - RIM_UNDER - Z0)[hang], MAX_RAISE))  # nor under a rim
    raise_[keep] = 0.0
    Zn = Z0 + raise_
    # slope limit round the skirts: no cell within 3 m of a skirt may sit more than SLOPE cm/m under a neighbour. This
    # fills the 1-cell pits the coverage raster leaves between overlapping skirts and next to ring-shaped skirts (a
    # backdrop skirt rim hung 40 cm over one, round 8). Roads, lanes, rails and the canal stay protected.
    near = ndimage.binary_dilation(cover, iterations=3) & ~keep
    Zf = slope_fill(Zn, Z0, near)
    report["pit_filled"] = int((Zf - Zn > 2.0).sum())
    # ruin apron tips that reach past their skirt (B5_CornerL: one 25 cm cell 30-45 cm over the skirt's tapered edge):
    # lift the 4 landscape vertices round each hanging base point to RIM_UNDER under it (never roads, never a vertex
    # under a skirt's full surface), then blend again
    Zr, n_tip = rim_tips(Zf, Z0, scene, keep, inner)
    report["rim_tip_vertices"] = n_tip
    Zn = slope_fill(Zr, Z0, near | (Zr - Zf > 1.0))
    raise_ = Zn - Z0
    report.update(skirts=nsk, ruins=nru, cover_cells=int(cover.sum()), hang_cells=int(hang.sum()),
                  raised_cells=int((raise_ > 2.0).sum()), raised_outside=int(((raise_ > 2.0) & out).sum()),
                  max_raise=round(float(raise_.max()), 1), protected_blocked=int(((Zo - Z0) > 2.0)[keep].sum()))
    return Zn, raise_, cover


def paint(raise_, cover, report):
    """rubble on the new slopes outside the skirts (weights sum to 255)."""
    W = {n: np.fromfile(R6 + "pre_r6_layer_%s.raw" % n, dtype=np.uint8).reshape(V, V).astype(np.float64) for n in LAYERS}
    a = np.clip(raise_ / 25.0, 0.0, 1.0) * 0.72
    a[cover] = np.clip(raise_[cover] / 25.0, 0.0, 1.0) * 0.5
    a = ndimage.gaussian_filter(a, 0.7)
    for n in LAYERS:
        target = 255.0 if n == "BerlinRubble" else 0.0
        W[n] = W[n] * (1.0 - a) + target * a
    tot = sum(W.values())
    out = {}
    for n in LAYERS:
        out[n] = W[n] * 255.0 / np.maximum(tot, 1e-6)
    # integer weights summing exactly to 255: put the rounding rest on the largest layer
    ints = {n: np.floor(out[n]).astype(np.int32) for n in LAYERS}
    rest = 255 - sum(ints.values())
    big = np.argmax(np.stack([out[n] for n in LAYERS]), axis=0)
    for k, n in enumerate(LAYERS):
        ints[n] = ints[n] + np.where(big == k, rest, 0)
    report["painted_cells"] = int((a > 0.05).sum())
    return {n: np.clip(ints[n], 0, 255).astype(np.uint8) for n in LAYERS}


def preview(Z0, Zn, raise_, tag):
    r = np.clip(raise_ / 150.0, 0, 1)
    gy, gx = np.gradient(Zn)
    shade = np.clip(0.7 + (gx - gy) * 0.012, 0.2, 1.2)
    img = np.stack([shade * 190 + r * 60, shade * 185 * (1 - 0.5 * r), shade * 175 * (1 - 0.7 * r)], -1)
    # rows of the image = x (north up), cols = y: Z[j, i] -> transpose and flip
    img = np.transpose(img, (1, 0, 2))[::-1]
    Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)).save(R6 + "mounds_%s.png" % tag)


YARD_R15 = SAVED + "rail/yard_r15.json"


def yard_r15(Z, report):
    """round 15: the freight-yard throat's bed (lead ramp off the main embankment, branch, sidings) on top of
    everything else, so a rebuild from the pre-round-6 baseline keeps the switches seated (bku_rail_yard.py). The hill
    and the mounds before it run with PRE_R15 protection: they then come out as they were when the bed was cut."""
    if not os.path.exists(YARD_R15):
        return Z
    import bku_rail_yard as ry
    Zn, rep = ry.yard_bed(Z, json.load(open(YARD_R15)), protected(skip=("r15_",)))
    report["r15_yard"] = rep
    return Zn


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("scene")
    ap.add_argument("--features", default="")
    ap.add_argument("--dry", action="store_true")
    a = ap.parse_args()
    global PRE_R15
    Z0 = load_heights(R6 + "pre_r6_height.raw")
    report = {}
    PRE_R15 = os.path.exists(YARD_R15)
    if a.features:
        import bku_r6_features as feats
        Z0, extra_paint = feats.apply(a.features, Z0, report)
    else:
        extra_paint = None
    scene = json.load(open(R6 + "scene_%s.json" % a.scene))
    Zn, raise_, cover = mounds(Z0, scene, report)
    PRE_R15 = False
    Zn = yard_r15(Zn, report)
    layers = paint(raise_, cover, report)
    if extra_paint is not None:
        layers = extra_paint(layers)
    preview(Z0, Zn, raise_, a.scene)
    report["scene"] = a.scene
    json.dump(report, open(R6 + "gen_%s.json" % a.scene, "w"), indent=1)
    print(report)
    if not a.dry:
        save_heights(Zn, TERRAIN + "BKU_height.raw")
        for n in LAYERS:
            layers[n].tofile(TERRAIN + "BKU_layer_%s.raw" % n)
        print("written terrain/BKU_height.raw + layers")


if __name__ == "__main__":
    main()
