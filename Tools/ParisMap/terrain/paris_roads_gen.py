"""Road meshes of the avenues and the quays: 40 m ribbons that follow the terrain, with raised pavements and the Berlin road
atlases (Source/Tools/BerlinMap/roads, u = (D - d) / 2D across, v = metres / 40 along).

Called by paris_dress_gen.py. Writes Saved/Paris/terrain/roads/meshes/<name>.npz (format of rd_fbx_blender.py) and roads.json.
Then:  bash run_roads.sh     Blender -> FBX -> /Game/.../Paris/Terrain/Roads
No collision and no navigation: units keep driving on the landscape under them.
"""
import json
import math
import os
import shutil

import numpy as np
from scipy import ndimage

import paris_terrain_gen as tg

OUT = os.environ.get("PARIS_ROADS_OUT") or os.path.join(tg.ROOT, "Saved", "Paris", "terrain", "roads")
PER, CHUNK, LIFT, RAISE = 40.0, 40, 5.0, 9.0            # metres of one atlas period, metres per mesh, cm over the ground, cm pavement
TIERS = {"M_A": dict(half=11.1, D=14.0, kerb=8.0, across=(0.0, 1.15, 2.3, 3.7, 5.2, 6.7, 7.9, 8.0, 8.35, 9.7, 11.1)),
         "D_A": dict(half=7.2, D=8.4, kerb=3.65, across=(0.0, 1.2, 2.4, 3.55, 3.65, 4.0, 5.6, 7.2))}
TIERS["B_A"] = dict(half=5.4, D=8.4, kerb=3.65, across=(0.0, 1.2, 2.4, 3.55, 3.65, 4.0, 5.4), atlas="D_A")      # back streets of round 7: the quay's picture, less pavement
# earlier roads win at a junction
ROADS = (("champs", "M_A"), ("stgermain", "M_A"), ("kleber", "M_A"), ("quay_n", "D_A"), ("quay_s", "D_A"))


def _line(points):
    import paris_dress_gen as dg
    pts = dg.resample(points, 100.0)
    at = np.array([p for p, _ in pts])
    at = np.stack([ndimage.gaussian_filter1d(at[:, k], 4.0, mode="nearest") for k in (0, 1)], 1)   # soft bends
    tan = np.gradient(at, axis=0)
    return at, tan / np.linalg.norm(tan, axis=1)[:, None]


def build(dress):
    g, rng = dress.g, np.random.default_rng(1910)
    shutil.rmtree(OUT, ignore_errors=True)
    os.makedirs(OUT + "/meshes")

    def ground(x, y):
        return ndimage.map_coordinates(g.Z, [(tg.SIZE_X / 2.0 - x) / 100.0, (y + tg.SIZE_Y / 2.0) / 100.0], order=1, mode="nearest")
    lookup = lambda field, x, y: ndimage.map_coordinates(field.astype(float), [(tg.SIZE_X / 2.0 - x) / 100.0, (y + tg.SIZE_Y / 2.0) / 100.0], order=1, mode="nearest")
    smooth = ndimage.gaussian_filter(g.Z, 3.0)
    hole = np.clip(smooth - g.Z, 0.0, None)                                  # how deep a shell crater lies here
    ragged = tg.noise(910, 2.0)
    square = tg.soft(g.look("cobble"), 1) > 0.5
    yards = np.zeros(tg.SHAPE, dtype=bool)
    for fid in ("hq_1", "hq_2", "hq_soviet"):                               # the yards have their own ground
        yards |= g.dist_point(g.feature(fid).points[0]) < 4500.0
    for f in g.spec.features:
        if f.raw.get("paris") == "nest":
            yards |= g.dist_point(f.points[0]) < 900.0
    ends = np.full(tg.SHAPE, 1e6)                                             # metres of road left before a yard: the last 8 m break off piece by piece
    if tg.ROUND5:
        for fid in ("hq_1", "hq_2", "hq_soviet"):
            ends = np.minimum(ends, g.dist_point(g.feature(fid).points[0]) - 4500.0)
        for f in g.spec.features:
            if f.raw.get("paris") == "nest":
                ends = np.minimum(ends, g.dist_point(f.points[0]) - 900.0)
    done, chunks, triangles = np.zeros(tg.SHAPE, dtype=bool), [], 0
    import paris_back_streets as bs
    for rid, key in ROADS + tuple((n, "B_A") for n in bs.STREETS):
        tier, line = TIERS[key], bs.STREETS[rid]["pts"] if rid in bs.STREETS else next(p for p in g.spec.paths if p.id == rid).pts
        across = np.array([-d for d in tier["across"][:0:-1]] + list(tier["across"]))
        at, tan = _line(line)
        nrm = np.stack([-tan[:, 1], tan[:, 0]], 1)
        X, Y = at[:, 0][:, None] + nrm[:, 0][:, None] * across * 100.0, at[:, 1][:, None] + nrm[:, 1][:, None] * across * 100.0
        up = np.where(np.abs(across) >= tier["kerb"], RAISE, 0.0)
        Z = ground(X, Y) + LIFT + up + np.where(np.abs(across) >= tier["half"] - 0.01, -14.0, 0.0)      # the outer edge dips into the ground
        S = np.arange(len(at)).astype(float)
        cx, cy = (X[:-1, :-1] + X[1:, 1:]) / 2.0, (Y[:-1, :-1] + Y[1:, 1:]) / 2.0
        rough = lookup(ragged, cx, cy)
        inside = (np.abs(cx) < g.spec.xmax + 1500.0) & (np.abs(cy) < g.spec.ymax + 1500.0)
        keep = inside & (lookup(square, cx, cy) < 0.5) & (lookup(yards, cx, cy) + 0.25 * rough < 0.5) & (lookup(done, cx, cy) < 0.5)
        keep &= lookup(ends, cx, cy) + 480.0 * rough > 420.0
        keep &= lookup(hole, cx, cy) + 4.0 * rough < 13.0                    # broken out round the shell craters
        keep &= lookup(dress.ruin_mask, cx, cy) < 0.5
        if rid in bs.STREETS:                                                # a back street has no square end: it goes under the dirt stone by stone
            left = np.minimum(S[:-1], S[-1] - S[1:])[:, None]
            keep &= left + 5.0 * rough - 0.35 * np.abs(cx - cx[:, :1]) / 100.0 > 5.0
        edge = np.abs((across[:-1] + across[1:]) / 2.0) > tier["half"] - 1.6
        keep &= ~(edge[None, :] & (rough > 0.75))                            # bitten pavement edge
        for c0 in range(0, len(at) - 1, CHUNK):
            c1 = min(c0 + CHUNK, len(at) - 1)
            cells = np.argwhere(keep[c0:c1])
            if len(cells) < 40:
                continue
            nc, v, uv, faces = len(across), [], [], []
            base = math.floor(S[c0] / PER)
            for i in range(c0, c1 + 1):
                for j in range(nc):
                    v.append((X[i, j], Y[i, j], Z[i, j]))
                    uv.append(((tier["D"] - across[j]) / (2 * tier["D"]), S[i] / PER - base))
            for i, j in cells:
                a = i * nc + j
                faces += [(a, a + 1, a + nc + 1), (a, a + nc + 1, a + nc)]
            v, faces = np.array(v), np.array(faces)
            used = np.unique(faces)
            remap = np.full(len(v), -1)
            remap[used] = np.arange(len(used))
            v, uv, faces = v[used], np.array(uv)[used], remap[faces]
            pivot = np.array([round(v[:, 0].mean()), round(v[:, 1].mean()), round(v[:, 2].mean())], float)
            name = "SM_ParisRoad_%s_%02d" % (rid, c0 // CHUNK)
            np.savez_compressed("%s/meshes/%s.npz" % (OUT, name), v=(v - pivot).astype(np.float32), uv=uv.astype(np.float32), f=faces.astype(np.int32),
                                m=np.zeros(len(faces), np.int32), slots=np.array(["MI_ParisRoad_" + tier.get("atlas", key)]))
            chunks.append({"name": name, "at": pivot.tolist(), "road": rid})
            triangles += len(faces)
        d = g.dist_line(line)
        done |= d < tier["half"] * 100.0 - 60.0
    dress.road_mesh = {rid for rid, _ in ROADS}
    with open(OUT + "/roads.json", "w") as handle:
        json.dump(chunks, handle, indent=1)
    return "%d road meshes, %d triangles" % (len(chunks), triangles)
