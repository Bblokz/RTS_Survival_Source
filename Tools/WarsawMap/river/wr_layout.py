"""Where everything of the River package stands. Writes Saved/Warsaw/river/placement.json (Blueprints) and instances.json (quay wall, small props; place.py reads it).

    python wr_layout.py      # also checks the clearances and draws layout.png
"""
import json
import math
import os
import random
import sys

import numpy as np

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import river_line as RL  # noqa: E402

exec(open(os.path.dirname(os.path.abspath(__file__)) + "/wr_assets.py").read())
BP = HOME + "/Blueprints/"
SHIP_AT = {"wreck_1": "Barge_Sand", "wreck_2": "Lighter", "wreck_3": "Tug", "wreck_4": "Tug", "wreck_5": "Lighter", "wreck_6": "Barge_Broken", "wreck_7": "RibWreck", "cover_1": "RibWreck", "cover_2": "Lighter"}
LANES = [(p["id"], [tuple(q[:2]) for q in p["points"]], float(p.get("width") or 600) / 2) for p in RL.LAYOUT["paths"] if len(p.get("points", [])) > 1]


def seat(x, y, half, yaw):
    """Pitch and roll that lay a thing of this half length on the ground, and the ground under it."""
    a = math.radians(yaw)
    z = lambda u, v: float(RL.ground_z(x + u * math.cos(a) - v * math.sin(a), y + u * math.sin(a) + v * math.cos(a)))
    pitch = math.degrees(math.atan2(z(half, 0) - z(-half, 0), 2 * half))
    roll = -math.degrees(math.atan2(z(0, half) - z(0, -half), 2 * half))
    return (z(half, 0) + z(-half, 0) + z(0, half) + z(0, -half)) / 4, pitch, roll


def lane_gap(x, y):
    return min(float(RL._seg_dist(x, y, pts)) - w for _, pts, w in LANES)


def actors():
    out = []

    def put(label, bp, at, yaw=0.0, ground=False, **kw):
        out.append({"label": label, "class": "%s%s.%s_C" % (BP, bp, bp), "at": [round(float(v), 1) for v in at], "yaw": round(yaw, 2), "scale": 1, "ground": ground, "tags": [], "props": {}, **kw})
    for n, c in RL.CROSS.items():
        put(n, "BP_WAR_" + n, (*c["at"], 0))
    for n, k in (("N", "BargeBridge"), ("M", "PontoonWreck"), ("S", "CzerniakowFord")):
        put("Slipway_" + n, "BP_WAR_Slipway_" + n, (*RL.SLIPS[k]["top"], 0))
    put("Sludge", "BP_WAR_Sludge", (0, 0, 0))
    put("Steamer", "BP_WAR_Steamer", (*RL.STEAMER["at"], 0), RL.STEAMER["yaw"], True)
    for k, kind in SHIP_AT.items():
        h = RL.HULLS[k]
        put(k, "BP_WAR_" + kind, (*h["at"], 0), h["yaw"], True, **({"dz": 60.0} if k == "wreck_2" else {}))
    for tag, kind in (("N", "Kierbedz"), ("S", "Poniatowski")):
        P = RL.piers()[tag]
        for x, y, yaw, i in P:
            put("Pier_%s%d" % (tag, i), "BP_WAR_Pier_" + kind, (x, y, 0), yaw, True)
        a, b = P[-2:]
        put("Span_" + tag, "BP_WAR_Span_" + kind, ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2, 0), a[2] + (180 if tag == "N" else 0), True)
    put("BerlingBoats", "BP_WAR_BerlingBoats", (*RL.BOATS, 0), 0, True, dz=5.0)
    return out


def instances(placed):
    """{mesh: [(x, y, z, yaw, pitch, roll, sx, sy, sz)]}"""
    r, out = random.Random(1945), {}

    def put(mesh, x, y, z, yaw, pitch=0.0, roll=0.0, s=(1, 1, 1)):
        out.setdefault(SM + mesh, []).append([round(float(v), 3) for v in (x, y, z, yaw, pitch, roll, *s)])
    for mesh, x, y, yaw, k in json.load(open(OUT + "quay_pieces.json")):
        put(mesh[len(SM):], x, y, 0, yaw, s=(k, 1, 1))
    solid = [(a["at"][0], a["at"][1], 2900 if a["label"] == "Steamer" else 1500 if "Pier" in a["label"] or "Span" in a["label"] else 1300 if a["label"].startswith(("wreck", "cover")) else 900) for a in placed
             if a["label"] not in ("Sludge",) and "Slipway" not in a["label"]] + [(*s["foot"], 1300) for s in RL.SLIPS.values()]
    taken = []

    def spot(lo, hi, room, tries=400):
        """A free place at lo..hi cm from a channel's middle, off lanes, crossings and wrecks."""
        for _ in range(tries):
            x, y = r.uniform(-31500, 31500), 0
            y = r.uniform(float(RL.yc(x)) - 6200, float(RL.yc(x)) + 6200)
            d = float(RL.channel_dist(x, y))
            if not lo < d < hi or lane_gap(x, y) < room or any(math.hypot(x - q[0], y - q[1]) < q[2] for q in solid) or any(math.hypot(x - q[0], y - q[1]) < q[2] + room for q in taken):
                continue
            if any(abs((x - c["at"][0]) * -c["dir"][1] + (y - c["at"][1]) * c["dir"][0]) < c["width"] / 2 + 500 and abs((x - c["at"][0]) * c["dir"][0] + (y - c["at"][1]) * c["dir"][1]) < 2600 for c in RL.CROSS.values()):
                continue
            taken.append((x, y, room))
            return x, y
        return None
    for mesh, n, lo, hi, room, half, sink, scale in (("MudPlates_A", 46, 1080, 2600, 260, 240, 0, (.8, 1.3)), ("MudPlates_B", 46, 1060, 2300, 300, 300, 0, (.8, 1.25)), ("MudPlates_C", 50, 1050, 3000, 170, 160, 0, (.7, 1.3)),
                                                     ("Trunk_A", 13, 1000, 2600, 420, 330, -8, (.85, 1.2)), ("Trunk_B", 20, 1000, 3200, 260, 200, -5, (.8, 1.2)), ("Flotsam", 26, 1040, 2200, 200, 150, -2, (.9, 1.15)),
                                                     ("Ribs_Small", 9, 1150, 3000, 330, 230, -8, (.9, 1.2)), ("Anchor", 7, 1100, 2800, 200, 110, -4, (1, 1.15)), ("Chain", 12, 1050, 2600, 260, 200, 0, (.9, 1.1))):
        for _ in range(n):
            p = spot(lo, hi, room)
            if p is None:
                print("no room for", mesh)
                continue
            yaw, k = r.uniform(0, 360), r.uniform(*scale)
            z, pitch, roll = seat(*p, half, yaw)
            put(mesh, *p, z + sink, yaw, pitch, roll, (k, k, k))
    return out


def corners(at, yaw, lo, hi, n=7):
    a = math.radians(yaw)
    for u in np.linspace(lo[0], hi[0], n):
        for v in np.linspace(lo[1], hi[1], 5):
            yield at[0] + u * math.cos(a) - v * math.sin(a), at[1] + u * math.sin(a) + v * math.cos(a)


def check(placed):
    """Every solid thing against every lane of the layout, and the ground under each ship."""
    bad = 0
    for a in placed:
        kind = a["class"].split(".")[-1][len("BP_WAR_"):-2]
        if SM + kind not in MESHES or not MESHES[SM + kind]["boxes"] or kind in RL.CROSS or "Slipway" in kind:
            continue
        lo = [min(b[i] for b in MESHES[SM + kind]["boxes"]) for i in range(3)]
        hi = [max(b[i + 3] for b in MESHES[SM + kind]["boxes"]) for i in range(3)]
        pts = list(corners(a["at"], a["yaw"], lo, hi))
        gap, lane = min((min(float(RL._seg_dist(*p, l)) - w for p in pts), n) for n, l, w in LANES)
        g = [float(RL.ground_z(*p)) for p in pts]
        near = min((min(math.hypot(p[0] - c["at"][0], p[1] - c["at"][1]) for p in pts), n) for n, c in RL.CROSS.items())
        ok = gap > 0
        bad += not ok
        print("%-14s %-18s lane %-22s %6.0f cm%s   ground %.0f..%.0f   %s %.0f m" % (a["label"], kind, lane, gap, "" if ok else " IN THE LANE", min(g), max(g), near[1], near[0] / 100))
    return bad


def main():
    placed = actors()
    inst = instances(placed)
    json.dump({"package": "River", "prefix": "WAR_RIV_", "actors": placed}, open(OUT + "placement.json", "w"), indent=1)
    json.dump(inst, open(OUT + "instances.json", "w"))
    print("actors", len(placed), "instances", {k[len(SM):]: len(v) for k, v in inst.items()}, "in lanes:", check(placed))


if __name__ == "__main__":
    main()
