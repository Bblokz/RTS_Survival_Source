"""Offline ruin-support QA for Field_BerlinKanal (round 8): does every ruin's base rest on something?

    python bku_r6_support.py <scene tag> [--top N]

A ruin's base (its mesh's lowest 40 cm, lowest point per 25 cm cell) is compared with its SUPPORT there: the higher of
the landscape (terrain/BKU_height.raw, bilinear like the engine) and the top surface of any footprint skirt
(BKU_Foot_* / *BerlinFoot* instances, rasterised at 20 cm from their triangles). The skirts have no collision, so an
engine trace cannot see them; a landscape-only test reports a ruin standing on its skirt as floating.
"""
import argparse
import json

import numpy as np

import bku_r6_gen as G

RES = 20.0
N = int(88400 / RES)


def bilinear(Z, x, y):
    j, i = G.idx(x, y)
    j0 = np.clip(np.floor(j).astype(int), 0, G.V - 2)
    i0 = np.clip(np.floor(i).astype(int), 0, G.V - 2)
    fj, fi = j - j0, i - i0
    return (Z[j0, i0] * (1 - fi) * (1 - fj) + Z[j0, i0 + 1] * fi * (1 - fj) + Z[j0 + 1, i0] * (1 - fi) * fj
            + Z[j0 + 1, i0 + 1] * fi * fj)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("scene")
    ap.add_argument("--top", type=int, default=12)
    a = ap.parse_args()
    scene = json.load(open(G.R6 + "scene_%s.json" % a.scene))
    Z = G.load_heights(G.TERRAIN + "BKU_height.raw")
    top = np.full(N * N, -1e9, np.float32)
    for r in scene["rows"]:
        if not (r["label"].startswith(("BKU_Foot_", "BKU_R6_Foot_")) or "BerlinFoot" in r["mesh"]):
            continue
        tris = G.world_tris(r)
        if tris is None:
            continue
        p = G.sample_tris(tris, spacing=RES * 0.7)
        ix = np.clip(((p[:, 0] + 44200) / RES).astype(int), 0, N - 1)
        iy = np.clip(((p[:, 1] + 44200) / RES).astype(int), 0, N - 1)
        np.maximum.at(top, iy * N + ix, p[:, 2].astype(np.float32))
    out = []
    for r in scene["rows"]:
        lab = r["label"]
        if not lab.startswith(("BKU_Ruin_", "BKU_R6_Row")) or "Backdrop" in lab:
            continue
        m = G.mesh(r["mesh"])
        if m is None:
            continue
        v, _ = m
        v = v[v[:, 2] <= v[:, 2].min() + 40.0]
        w = G.quat_rot(r["q"], v * np.asarray(r["s"])) + np.asarray(r["t"])
        key = (np.floor(w[:, 0] / 25.0).astype(np.int64) * 100000 + np.floor(w[:, 1] / 25.0).astype(np.int64))
        order = np.lexsort((w[:, 2], key))
        first = np.ones(len(order), bool)
        first[1:] = key[order][1:] != key[order][:-1]
        b = w[order][first]                                  # lowest point per 25 cm cell
        ix = np.clip(((b[:, 0] + 44200) / RES).astype(int), 0, N - 1)
        iy = np.clip(((b[:, 1] + 44200) / RES).astype(int), 0, N - 1)
        sk = np.full(len(b), -1e9)                           # skirt top within +-1 raster cell
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                sk = np.maximum(sk, top[np.clip(iy + dy, 0, N - 1) * N + np.clip(ix + dx, 0, N - 1)])
        sup = np.maximum(bilinear(Z, b[:, 0], b[:, 1]), sk)
        gap = b[:, 2] - sup
        out.append((lab, round(float(gap.max()), 1), len(gap), round(float((gap > 10).mean()), 3),
                    round(float((gap > 25).mean()), 3)))
    out.sort(key=lambda o: -o[1])
    print("ruins", len(out), "worst gap > 25 cm:", sum(o[1] > 25 for o in out), "> 15 cm:", sum(o[1] > 15 for o in out),
          "share of base cells > 25 cm (all ruins): %.4f" % (sum(o[4] * o[2] for o in out) / max(1, sum(o[2] for o in out))))
    for o in out[:a.top]:
        print("  ", o)
    json.dump(out, open(G.R6 + "support_%s.json" % a.scene, "w"))


if __name__ == "__main__":
    main()
