"""Road meshes of the great streets: 40 m ribbons that follow the terrain, with raised pavements and the Berlin road atlases (u = (D - d) / 2D across,
v = metres / 40 along). Adapted from Source/Tools/ParisMap/terrain/paris_roads_gen.py.

Called at the end of warsaw_dress_gen.py. Writes <gen>/roads/meshes/<name>.npz (format of rd_fbx_blender.py) and <gen>/roads/roads.json.
Then:  bash run_roads.sh <gen folder>     Blender -> FBX -> /Game/.../Warsaw/Terrain/Roads
No collision and no navigation: units keep driving on the landscape under them.
"""
import json
import math
import os
import shutil

import numpy as np
from scipy import ndimage

import warsaw_terrain_gen as tg

PER, CHUNK, LIFT, RAISE = 40.0, 40, 5.0, 9.0            # metres of one atlas period, metres per mesh, cm over the ground, cm pavement
TIERS = {"M_A": dict(half=11.0, D=14.0, kerb=8.0, across=(0.0, 1.15, 2.3, 3.7, 5.2, 6.7, 7.9, 8.0, 8.35, 9.7, 11.0)),      # asphalt with tram rails, 22 m
         "D_A": dict(half=7.6, D=8.4, kerb=3.65, across=(0.0, 1.2, 2.4, 3.55, 3.65, 4.0, 5.6, 7.6))}                      # setts, 16 m
# earlier roads win at a junction
ROADS = (("rd_marsz", "M_A"), ("rd_targowa", "M_A"), ("rd_jeroz", "M_A"), ("rd_royal", "D_A"), ("rd_river", "D_A"), ("rd_westav", "D_A"), ("rd_senat", "D_A"))
IDS = {r for r, _ in ROADS}


def build(dress):
    import warsaw_dress_gen as dg
    g, out = dress.g, os.path.join(tg.OUT, "roads")
    shutil.rmtree(out + "/meshes", ignore_errors=True)          # the FBX files of the last run stay until run_roads.sh writes new ones
    os.makedirs(out + "/meshes")

    def lookup(field, x, y):
        return ndimage.map_coordinates(field.astype(float), [(tg.SIZE_X / 2.0 - x) / 100.0, (y + tg.SIZE_Y / 2.0) / 100.0], order=1, mode="nearest")
    hole = np.clip(ndimage.gaussian_filter(g.Z, 3.0) - g.Z, 0.0, None)       # how deep a shell crater lies here
    ragged = tg.noise(910, 2.0)
    away = (g.bed_w > 0.0) | ((g.esc_s > 0.0) & (g.esc_s < 1.0)) | g.look("cobble", "crater", "radix") | dress.wheat                       # river, slope, squares
    for fid, (pts, width, _) in g.ramps.items():                             # the ramps bring their own paving
        away |= g.dist_line(pts) < width / 2.0 + 150.0
    done, chunks, triangles = np.zeros(tg.SHAPE, dtype=bool), [], 0
    for rid, key in ROADS:
        tier, line = TIERS[key], g.roads[rid][0]
        across = np.array([-d for d in tier["across"][:0:-1]] + list(tier["across"]))
        at = np.array([p for p, _ in dg.resample(line, 100.0)])
        at = np.stack([ndimage.gaussian_filter1d(at[:, k], 4.0, mode="nearest") for k in (0, 1)], 1)
        tan = np.gradient(at, axis=0)
        tan /= np.linalg.norm(tan, axis=1)[:, None]
        nrm = np.stack([-tan[:, 1], tan[:, 0]], 1)
        X, Y = at[:, 0][:, None] + nrm[:, 0][:, None] * across * 100.0, at[:, 1][:, None] + nrm[:, 1][:, None] * across * 100.0
        up = np.where(np.abs(across) >= tier["kerb"], RAISE, 0.0)
        Z = lookup(g.Z, X, Y) + LIFT + up + np.where(np.abs(across) >= tier["half"] - 0.01, -14.0, 0.0)      # the outer edge dips into the ground
        S = np.arange(len(at)).astype(float)
        cx, cy = (X[:-1, :-1] + X[1:, 1:]) / 2.0, (Y[:-1, :-1] + Y[1:, 1:]) / 2.0
        rough = lookup(ragged, cx, cy)
        keep = (np.abs(cx) < g.spec.xmax + 6000.0) & (np.abs(cy) < g.spec.ymax + 6000.0)
        keep &= lookup(away, cx, cy) + 0.25 * rough < 0.45
        keep &= lookup(g.dist_hq, cx, cy) + 480.0 * rough > 4300.0
        keep &= lookup(done, cx, cy) < 0.5
        keep &= lookup(hole, cx, cy) + 4.0 * rough < 13.0                    # broken out round the shell craters
        keep &= lookup(dress.ruin_mask, cx, cy) < 0.5
        left = np.minimum(S[:-1], S[-1] - S[1:])[:, None]                    # the ends break off stone by stone
        keep &= left + 5.0 * rough > 4.0
        edge = np.abs((across[:-1] + across[1:]) / 2.0) > tier["half"] - 1.8
        keep &= ~(edge[None, :] & (rough > 0.70))                            # bitten pavement edge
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
            name = "SM_WAR_Road_%s_%02d" % (rid[3:], c0 // CHUNK)
            np.savez_compressed("%s/meshes/%s.npz" % (out, name), v=(v - pivot).astype(np.float32), uv=uv.astype(np.float32), f=faces.astype(np.int32),
                                m=np.zeros(len(faces), np.int32), slots=np.array(["MI_WAR_Road_" + key]))
            chunks.append({"name": name, "at": pivot.tolist(), "road": rid})
            triangles += len(faces)
        done |= g.dist_line(line) < tier["half"] * 100.0 - 60.0
    dress.on_mesh = done
    with open(out + "/roads.json", "w") as handle:
        json.dump(chunks, handle, indent=1)
    return "%d road meshes, %d triangles" % (len(chunks), triangles)
