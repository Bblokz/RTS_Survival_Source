"""Lay the Ore cliff kit (kit C, fused natural crag) on the plateau faces and the open pit walls of
EnemyItem_WismutPlateau.

    python Source/Tools/EnemyItemMaps/wismut_cliffs.py        (after wismut_terrain_gen.py)

Same method as Source/Tools/FieldMaps/ovk_cliffs.py: the kit's own placer (ock_place.Layout.crag_face, Blender
project OreCliffKit/Model, imported read-only) with stations built here from the plateau and pit outlines. Writes
Saved/EnemyItemMaps/WismutPlateau/terrain/WP_cliffs.json (wismut_polish.step_cliffs places it: instanced, no
collision, no nav effect; the landscape under it does the blocking). Gaps are left at every ramp.
"""
import json
import math
import os
import random
import sys

import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
KIT = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/OreCliffKit/Model"
sys.dont_write_bytecode = True
sys.path.insert(0, KIT)
import ock_place  # noqa: E402

TERRAIN = os.path.join(ROOT, "Saved", "EnemyItemMaps", "WismutPlateau", "terrain")
LAYOUT = os.path.join(TERRAIN, "WP_layout.json")
OUT = os.path.join(TERRAIN, "WP_cliffs.json")
# face id, region, lip z m, foot z m, run m, downhill sign (+1 = away from the region), ramps that cut it
FACES = (("plateau", "plateau", 8.0, 0.0, 5.0, +1.0, ("ramp_gate", "ramp_incline", "ramp_forest")),
         ("pit", "pit", 0.0, -6.0, 4.5, -1.0, ("haul_sw", "haul_ne", "miners_stair")))
GAP_EXTRA_M = 5.0


class HeightMap:
    """z(x, y) in metres from the generator's raw heights (the placer's ground anchor for loose blocks)."""

    def __init__(self, lay):
        self.l = lay["landscape"]
        self.h = np.fromfile(lay["files"]["height"], dtype="<u2").reshape(self.l["verts_y"], self.l["verts_x"])

    def z(self, x, y):
        l = self.l
        fx = min(max((x * 100.0 - l["corner"][0]) / l["quad_cm"], 0.0), l["verts_x"] - 1.001)
        fy = min(max((y * 100.0 - l["corner"][1]) / l["quad_cm"], 0.0), l["verts_y"] - 1.001)
        ix, iy = int(fx), int(fy)
        tx, ty = fx - ix, fy - iy
        h = lambda i, j: (float(self.h[j, i]) - 32768.0) / 128.0
        return (h(ix, iy) * (1 - tx) * (1 - ty) + h(ix + 1, iy) * tx * (1 - ty) + h(ix, iy + 1) * (1 - tx) * ty +
                h(ix + 1, iy + 1) * tx * ty)


def outline_stations(poly_cm, lip_z, foot_z, run, sign):
    """One-metre stations round a closed outline. Returns s, lip, foot, out (downhill), tan in metres."""
    pts = np.asarray(list(poly_cm) + [poly_cm[0]], float) / 100.0
    seg = np.diff(pts, axis=0)
    L = np.r_[0.0, np.cumsum(np.hypot(*seg.T))]
    s = np.arange(0.0, L[-1], 1.0)
    px, py = np.interp(s, L, pts[:, 0]), np.interp(s, L, pts[:, 1])
    tx, ty = np.gradient(px), np.gradient(py)
    n = np.hypot(tx, ty)
    tx, ty = tx / n, ty / n
    area = 0.5 * float(np.sum(pts[:-1, 0] * pts[1:, 1] - pts[1:, 0] * pts[:-1, 1]))
    orient = 1.0 if area > 0 else -1.0          # counter-clockwise: the outward normal is (ty, -tx)
    ox, oy = orient * ty * sign, -orient * tx * sign
    lip = np.c_[px, py, np.full_like(px, lip_z)]
    foot = np.c_[px + ox * run, py + oy * run, np.full_like(px, foot_z)]
    return s, lip, foot, np.c_[ox, oy], np.c_[tx, ty]


def split(s, lip, foot, out, tan, gaps):
    segs = []
    ok = np.ones(len(s), dtype=bool)
    for a, b in gaps:
        ok &= ~((s > a) & (s < b))
    idx = np.flatnonzero(ok)
    if len(idx) == 0:
        return segs
    for run in np.split(idx, np.flatnonzero(np.diff(idx) > 1) + 1):
        if len(run) < 6:
            continue
        ss = s[run] - s[run][0]
        segs.append(dict(length=float(ss[-1]), s=ss, lip=lip[run], foot=foot[run], out=out[run], tan=tan[run],
                         open0=True, open1=True))
    return segs


def _dist_line(x, y, pts):
    best = 1e12
    for (ax, ay), (bx, by) in zip(pts, pts[1:]):
        dx, dy = bx - ax, by - ay
        t = max(0.0, min(1.0, ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy + 1e-9)))
        best = min(best, math.hypot(x - ax - t * dx, y - ay - t * dy))
    return best


def clear_of_ways(lay, feats, inst):
    """No kit piece on a ramp, the haul road, a track, a resource, a gun pit or the trench line."""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import wismut_plan as plan
    x, y = inst["x"], inst["y"]
    reach = 250.0 * inst.get("scale", 1.0)
    for f in feats.values():
        if f["kind"] == "ramp":
            line = f.get("centreline") or f["points"]
            if _dist_line(x, y, line) < (f.get("width") or 1000.0) / 2.0 + 250.0 + reach:
                return False
        if f["kind"] == "resource" and any(math.hypot(x - p[0], y - p[1]) < 550.0 + reach for p in f["points"]):
            return False
    for p in lay["paths"]:
        if p["id"] in ("haul_road", "east_track", "woods_track", "north_track"):
            if _dist_line(x, y, p["points"]) < (650.0 if p["id"] == "haul_road" else 350.0) + reach:
                return False
    pits = {q[0]: (q[2], q[3]) for q in plan.PITS}
    if any(math.hypot(x - a, y - b) < 900.0 + reach for a, b in pits.values()):
        return False
    loose = inst.get("role") in ("talus", "chunk")           # no fallen blocks in the strip behind the trench
    for _, start, mid, end in plan.TRENCHES:
        if _dist_line(x, y, [pits[start]] + list(mid) + [pits[end]]) < (1500.0 if loose else 450.0) + reach:
            return False
    return True


def main():
    lay = json.load(open(LAYOUT))
    feats = {f["id"]: f for f in lay["features"]}
    regions = {r["id"]: r for r in lay["regions"]}
    ock_place.SLOPE = 0.55
    layout = ock_place.Layout(HeightMap(lay), seed=1947)
    fs, all_gaps = {}, {}
    for face, rid, lip_z, foot_z, run, sign, ramps in FACES:
        s, lip, foot, out, tan = outline_stations(regions[rid]["points"], lip_z, foot_z, run, sign)
        gaps = []
        for fid in ramps:
            f = feats[fid]
            line = np.asarray(f.get("centreline") or f["points"], float) / 100.0
            # the station nearest to the ramp's centre line is where the ramp cuts the face
            d = np.min(np.hypot(lip[:, None, 0] - line[None, :, 0], lip[:, None, 1] - line[None, :, 1]), axis=1)
            s0 = float(s[int(np.argmin(d))])
            half = (f.get("width") or 1000.0) / 200.0 + GAP_EXTRA_M
            gaps.append((s0 - half, s0 + half))
        all_gaps[face] = gaps
        fs[face] = split(s, lip, foot, out, tan, gaps)
        for seg in fs[face]:
            layout.crag_face(face, seg)
    # the same breaks as the gorge (ovk_cliffs polish r2/r3): jitter, holes where only scree stays, sunk pieces
    rng = random.Random(1976)
    kept = []
    # critique r1 #1/#2: the talus was one evenly spaced file of the same scree piece and the lips made a parapet.
    # Talus now comes in heaps (a slow keep/drop wave along the face), mixed pieces, any yaw, sunk; the lips are
    # thinned and pressed into the edge.
    talus_mix = (("Scree5", 0.34), ("Scree9", 0.2), ("Chunk3", 0.16), ("Chunk4", 0.14), ("Chunk6", 0.08), ("Block2", 0.08))
    wave_phase = {"plateau": rng.uniform(0, 6.3), "pit": rng.uniform(0, 6.3)}
    n_talus = 0
    n_face = 0
    for i in layout.inst:
        role = i.get("role")
        if role == "talus":
            n_talus += 1
            wave = (math.sin(n_talus * 0.21 + wave_phase[i["face"]]) + 0.6 * math.sin(n_talus * 0.057 + 1.3) +
                    0.5 * math.sin(n_talus * 0.83))
            if wave < 0.25 and rng.random() > 0.08:
                continue
            r = rng.random()
            acc = 0.0
            for piece, share in talus_mix:
                acc += share
                if r <= acc:
                    i["piece"] = piece
                    break
            a, d = rng.uniform(0, 6.283), rng.uniform(0.0, 260.0)
            i["x"] = round(i["x"] + d * math.cos(a), 1)
            i["y"] = round(i["y"] + d * math.sin(a), 1)
            i["yaw"] = round(rng.uniform(-180.0, 180.0), 2)
            i["scale"] = round(i["scale"] * (rng.uniform(0.55, 0.95) if rng.random() < 0.65 else rng.uniform(1.0, 1.5)), 3)
            i["z"] = round(i["z"] - rng.uniform(35.0, 110.0) * i["scale"], 1)
            i["pitch"] = round(rng.uniform(-9.0, 9.0), 2)
            i["roll"] = round(rng.uniform(-9.0, 9.0), 2)
        if role == "chunk":
            i["yaw"] = round(rng.uniform(-180.0, 180.0), 2)
            i["scale"] = round(i["scale"] * rng.uniform(0.6, 1.3), 3)
            i["z"] = round(i["z"] - rng.uniform(30.0, 90.0), 1)
        if role == "lip":
            if rng.random() < 0.72:                 # r2 #4: the rim course made a flat parapet; a few stay
                continue
            i["z"] = round(i["z"] - rng.uniform(45.0, 110.0), 1)
        if role in ("face", "lip", "end"):
            # r3 #3: one level course read as a retaining wall: heights and sizes are staggered
            i["scale"] = round(i["scale"] * rng.uniform(0.7, 1.28), 3)
            i["yaw"] = round(i["yaw"] + rng.uniform(-16.0, 16.0), 2)
            i["z"] = round(i["z"] + rng.uniform(-230.0, -40.0), 1)      # r4: none may float
            i["roll"] = round(i.get("roll", 0.0) + rng.uniform(-5.0, 5.0), 2)
        if role == "face":
            n_face += 1
            run = math.sin(n_face * 0.55 + wave_phase[i["face"]] * 2.0) + 0.7 * math.sin(n_face * 0.17 + 0.6)
            if run < -0.2:                          # r4: the south band still read as one mass                         # r2 #4: whole runs of bare face between the crags
                continue
        if role == "face" and rng.random() < 0.2:
            i["z"] = round(i["z"] - rng.uniform(100.0, 220.0), 1)
        kept.append(i)
    kept = [i for i in kept if clear_of_ways(lay, feats, i)]
    layout.inst = kept
    counts, per_face, roles = {}, {}, {}
    for i in layout.inst:
        counts[i["piece"]] = counts.get(i["piece"], 0) + 1
        per_face[i["face"]] = per_face.get(i["face"], 0) + 1
        roles[i.get("role")] = roles.get(i.get("role"), 0) + 1
    tris = sum(ock_place.PIECES.get(i["piece"], {}).get("triangles_lod0", 0) for i in layout.inst)
    doc = dict(map="EnemyItem_WismutPlateau", units="cm and degrees, Unreal world", kit="OreCliffKit",
               mesh_path="/Game/RTS_Survival/Blueprints/Environment/OreMountains/CliffKit/Meshes/SM_OreCliff_<piece>",
               face_lengths_m={k: round(sum(s["length"] for s in v), 1) for k, v in fs.items()}, gaps_m=all_gaps,
               counts=counts, per_face=per_face, total_instances=len(layout.inst), triangles_lod0=tris,
               instances=layout.inst)
    with open(OUT, "w") as handle:
        json.dump(doc, handle, separators=(",", ":"))
    print("PLACED", len(layout.inst), "instances", per_face, "roles", roles, "tris LOD0", tris)
    print("  counts", dict(sorted(counts.items())))
    print("  gaps", all_gaps)
    print("  wrote", OUT)


if __name__ == "__main__":
    main()
