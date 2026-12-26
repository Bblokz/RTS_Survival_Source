"""Does every picture over the river hold something of ours that moves? Plain camera arithmetic, used by lrv_place.py to fill the gaps.

    python lrv_coverage.py sizes    -> lrv_moving.json: per object the part that visibly moves (numpy, from Blender's mesh_*.npz)
    python lrv_coverage.py [plan]   -> share of views with movement for offline_plan.json or placed.json

Camera: the game's (90 degrees wide, 16:9, 58 down, looking west), 52 m arm = the widest zoom, 30 m = the usual one. A part counts when,
within 4 seconds, points of it travel 4 pixels or more at 1600 pixels width and these points span 40 pixels or more. Reeds, thistles and
the bubbles in the sludge (many, but each is small) are not counted, nor is the dust, which is meant to be faint. Not known here: what stands in front (lrv_dry_run.py asks with rays).
"""
import json
import math
import os
import sys

ROOT = "D:/UE5Projects/RTS_Survival/"
HERE = os.path.dirname(os.path.abspath(__file__))
SAVED = ROOT + "Saved/Warsaw/living_river/"
SIZES = os.path.join(HERE, "lrv_moving.json")
WIDTH, MOVE_PX, SPAN_PX = 1600.0, 4.0, 40.0
SMALL = ("SludgeHeave", "DustStreak")
ARMS = (5200.0, 3000.0)
# terrain's own pictures of the river (warsaw_shots.py): name, x, y, pitch, arm
NAMED = [("04_ford_beach", -3500, 13500, 55, 5200.0), ("05_island", -2500, 8600, 55, 5200.0), ("06_barge_bridge", 8500, 2200, 55, 5200.0), ("07_quay_south", -16500, 5600, 55, 5200.0)]
NAMED += [(n + z, x, y, 58, arm) for n, x, y in (("30_riverbed", 27400, 800), ("31_sludge_shore", 3500, 2350)) for z, arm in (("_close", 1200.0), ("_usual", 3000.0), ("_wide", 5200.0))]
# what is not in an npz: soft sheets and smoke. (radius of the moving part in cm, centre)
SOFT = {"DustStreak": (500.0, (0, 0, 20)), "MarshFog": (900.0, (0, 0, 20)), "Smoulder": (150.0, (40, 30, 170))}

SHEET = {"MarshFog": ((500, 0), (-500, 0), (0, 300), (0, -300)), "DustStreak": ((250, 0), (-250, 0))}      # inner half of the sheets


def bed(x, y):
    """The dry bed, the island and both channels: between the quay wall and the beach of Praga (from the layout's channel lines)."""
    return -29000 <= x <= 29000 and _line(_L["sludge_w"], x) - 1500 <= y <= _line(_L["sludge_e"], x) + 1500


def _line(points, x):
    for (x0, y0), (x1, y1) in zip(points[:-1], points[1:]):
        if min(x0, x1) <= x <= max(x0, x1):
            return y0 + (y1 - y0) * (x - x0) / (x1 - x0)
    return points[0][1] if abs(x - points[0][0]) < abs(x - points[-1][0]) else points[-1][1]


_L = {r["id"]: r["line"] for r in json.load(open(ROOT + "MapDesigner/Warsaw/warsaw_C.layout.json", encoding="utf-8"))["regions"] if r["id"] in ("sludge_w", "sludge_e")}


def views(step=2000):
    """[(name, camera position, pitch, arm)]: terrain's pictures, then a grid over the bed at both zooms."""
    rows = [(n, x, y, p, arm) for n, x, y, p, arm in NAMED]
    rows += [("%d,%d@%d" % (x, y, arm / 100), x, y, 58, arm) for arm in ARMS for x in range(-28000, 28001, step) for y in range(-4000, 18001, step) if bed(x, y)]
    return [(n, (x, y + arm * math.cos(math.radians(p)), -250 + arm * math.sin(math.radians(p))), p, arm) for n, x, y, p, arm in rows]


def on_screen(view, q, edge=0.86):
    """Depth (cm) of the point when it lies inside the picture, else None."""
    _n, (cx, cy, cz), pitch, _arm = view
    dx, dy, dz = q[0] - cx, q[1] - cy, q[2] - cz
    c, s = math.cos(math.radians(pitch)), math.sin(math.radians(pitch))
    depth = -dy * c - dz * s
    if depth <= 0:
        return None
    a, b = dx / depth, (-dy * s + dz * c) / depth * 16 / 9
    return depth if abs(a) < edge and abs(b) < edge else None


def pixels(cm, depth):
    return cm / depth * WIDTH / 2


def load_sizes():
    return json.load(open(SIZES))


def moving(kind, sizes, depth):
    """Does this kind visibly move at this depth?"""
    if kind in SMALL:
        return False
    if kind in SOFT:
        return pixels(SOFT[kind][0] * 2, depth) >= SPAN_PX
    s = sizes.get(kind)
    if not s:
        return False
    return any(pixels(travel, depth) >= MOVE_PX and pixels(span, depth) >= SPAN_PX for travel, span in s["parts"])


def centre(kind, sizes, at, yaw):
    c = SOFT[kind][1] if kind in SOFT else sizes.get(kind, {}).get("centre", (0, 0, 100))
    a = math.radians(yaw)
    return at[0] + c[0] * math.cos(a) - c[1] * math.sin(a), at[1] + c[0] * math.sin(a) + c[1] * math.cos(a), at[2] + c[2]


def seen_by(rows, sizes, kind, at, yaw, ray=None):
    """Numbers of the views in which this piece visibly moves."""
    q, result = centre(kind, sizes, at, yaw), []
    points, a = [q], math.radians(yaw)
    for u, v in SHEET.get(kind, ()):                          # a wide sheet is seen when a dense part of it is
        points.append((q[0] + u * math.cos(a) - v * math.sin(a), q[1] + u * math.sin(a) + v * math.cos(a), q[2]))
    for i, v in enumerate(rows):
        for q in points:
            depth = on_screen(v, q)
            if depth is not None and moving(kind, sizes, depth) and (ray is None or ray(v[1], q)):
                result.append(i)
                break
    return result


def kind_of(label):
    return label.split("_")[2]


def report(placed, ray=None):
    rows, sizes = views(), load_sizes()
    hits = {i: set() for i in range(len(rows))}
    for p in placed:
        for i in seen_by(rows, sizes, kind_of(p["label"]), p["at"], p["yaw"], ray):
            hits[i].add(p["label"])
    result = {}
    for name, pick in [("named", [i for i, v in enumerate(rows) if "@" not in v[0]])] + [("grid %d m" % (a / 100), [i for i, v in enumerate(rows) if "@" in v[0] and v[3] == a]) for a in ARMS]:
        full = [i for i in pick if hits[i]]
        result[name] = dict(views=len(pick), moving=len(full), share=round(100.0 * len(full) / len(pick)), pieces_median=sorted(len(hits[i]) for i in pick)[len(pick) // 2], empty=[rows[i][0] for i in pick if not hits[i]])
    return result


def make_sizes():
    import numpy as np
    sys.path.insert(0, HERE)
    import lrv_motion as M
    import lrv_pose
    result = {}
    for name in sorted(os.listdir(SAVED + "test")):
        if not name.startswith("mesh_") or "Reed" in name or "DustSnake" in name:
            continue
        z = np.load(SAVED + "test/" + name)
        L, D = z["co"] * (1, -1, 1), z["data"]
        frames = np.stack([L + lrv_pose.offsets(L, D, t) for t in np.arange(0, M.LOOP, 0.25)])
        windows = [frames[k:k + 16] for k in range(0, 96, 16)]
        travel = np.stack([np.linalg.norm(w.max(0) - w.min(0), axis=1) for w in windows])
        middle = np.median(travel, axis=0)                      # what a point does in an ordinary 4 seconds
        parts = []
        for least in (8, 12, 20, 30, 45, 70):
            on = middle >= least
            if on.sum() > 3:
                p = L[on]
                parts.append((least, round(float(np.linalg.norm(p.max(0) - p.min(0))))))
        on = middle >= (20 if (middle >= 20).sum() > 3 else 8)
        key = name[5:-4].replace("SM_WAR_LRV_", "")
        result[key] = dict(parts=parts, centre=[round(float(v)) for v in (np.median(L[on], axis=0) if on.any() else (0, 0, 100))])
        print(key, result[key])
    json.dump(result, open(SIZES, "w"), indent=1)


if __name__ == "__main__":
    if sys.argv[1:] == ["sizes"]:
        make_sizes()
    else:
        plan = json.load(open(SAVED + (sys.argv[1] if len(sys.argv) > 1 else "offline_plan.json")))
        print("pieces", len(plan["placed"]))
        for k, v in report(plan["placed"]).items():
            print(k, json.dumps(v))
