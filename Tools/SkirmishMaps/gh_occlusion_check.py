"""Offline camera-occlusion estimate for SK_Greenhouse (no engine): which ground the default game camera cannot see.

    python gh_occlusion_check.py

The game camera looks north, 65 to 70 degrees down (65 used: the worse case). A ground point is hidden when the ray
from it towards the camera (south and up, 2.14 m up per metre south) passes through a dressed mesh. Meshes are taken
as upright cylinders from the kit's bounds and the plant build reports (trees: canopy = upper 65 %, a thin trunk
below). An estimate, not a render: it over-counts open frames (ribs, glazing bars) and thin crowns.
Writes Saved/SkirmishMaps/Greenhouse/occlusion.txt.
"""
import json
import math
import os
from collections import Counter

import numpy as np

ROOT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Greenhouse/"
KIT = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Greenhouse/Model/gh_kit.json"
KIT_R2 = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Greenhouse/Model/gh_r2_kit.json"
VEG = "D:/UE5Projects/RTS_Survival/_AssetSource/GreenhouseVegetation/"
TAN = math.tan(math.radians(65.0))
MIN_TOP = 250.0          # lower things hide nothing a unit could stand behind


def load():
    layout = json.load(open(ROOT + "terrain/GH_layout.json"))
    dress = json.load(open(ROOT + "terrain/GH_dress.json"))
    kit = json.load(open(KIT))["meshes"]
    if os.path.exists(KIT_R2):                       # round 2: curtain walls, pylons, the tall dome rib
        for name, m in json.load(open(KIT_R2))["meshes"].items():
            kit[name] = m                             # the loose shards are instances too (far under MIN_TOP)
    veg = {}
    for f in ("Build_Report.json", "Tree_Build_Report.json"):
        veg.update(json.load(open(VEG + f)))
    ls = layout["landscape"]
    n = ls["verts_x"]
    raw = np.fromfile(ROOT + "terrain/GH_height.raw", dtype="<u2").reshape(n, n).astype(np.float64)
    grid = (raw - 32768.0) * 100.0 / 128.0          # [east index][north index]
    return layout, dress, kit, veg, grid


def cylinders(dress, kit, veg):
    """(x, y, radius, z0, z1, name) per blocking part, world cm."""
    out = []
    for e in dress["inst"]:
        name = e["mesh"].rsplit("/", 1)[1]
        sx, sy, sz = e["s"]
        yaw = math.radians(e["yaw"])
        c, s = math.cos(yaw), math.sin(yaw)
        if name in kit:
            lo, hi = kit[name]["bounds_m_unreal"]
            top = e["z"] + hi[2] * 100.0 * sz
            if hi[2] * 100.0 * sz < MIN_TOP or name in ("SM_GH_PoolWater", "SM_GH_Stair"):
                continue
            if name == "SM_GH_Specimen":
                out.append((e["x"], e["y"], 520.0, e["z"], top, name))
                continue
            if name.startswith("SM_GH_Bed_boiler"):
                out.append((e["x"], e["y"], 900.0, e["z"], top, name))
                continue
            if name.startswith("SM_GH_Bed_"):
                continue
            r = max(abs(lo[1]), abs(hi[1])) * 100.0 * sy
            if name.startswith("SM_GH_Pylon") or name == "SM_GH_Post_Tall":
                out.append((e["x"], e["y"], 70.0, e["z"], top, name))        # a 1.1 m lattice shaft
                continue
            if name.startswith("SM_GH_DomeRib"):
                # the rib leans inward: three stations up the arc
                for f, zf in ((0.1, 0.45), (0.5, 0.85), (0.9, 1.0)):
                    ly = hi[1] * 100.0 * f
                    px, py = e["x"] + c * 250.0 - s * ly, e["y"] + s * 250.0 + c * ly
                    out.append((px, py, 120.0, e["z"] + hi[2] * 100.0 * (zf - 0.3), e["z"] + hi[2] * 100.0 * zf, name))
                continue
            length = (hi[0] - lo[0]) * 100.0 * sx
            steps = max(1, int(length // 170.0))
            for k in range(steps):
                lx = (lo[0] * 100.0 * sx) + length * (k + 0.5) / steps
                out.append((e["x"] + c * lx, e["y"] + s * lx, max(60.0, min(r, 140.0)), e["z"], top, name))
        elif name in veg:
            dx, dy, dz = veg[name]["dimensions_m"]
            h = dz * 100.0 * sz
            if h < MIN_TOP:
                continue
            r = max(dx, dy) * 50.0 * sx
            if "Tree" in name or "GlasshouseCrown" in name:
                out.append((e["x"], e["y"], r * 0.75, e["z"] + (0.35 * h if "Tree" in name else 0.0), e["z"] + h, name))
                if "Tree" in name:
                    out.append((e["x"], e["y"], 70.0, e["z"], e["z"] + 0.35 * h, name))
            else:
                out.append((e["x"], e["y"], r * 0.6, e["z"], e["z"] + h, name))
        else:
            raise SystemExit("occlusion: no size known for " + name)
    return out


def main():
    layout, dress, kit, veg, grid = load()
    ls = layout["landscape"]
    cx0, cy0 = ls["corner"]
    q = ls["quad_cm"]
    n = ls["verts_x"]

    def gz(x, y):
        i = min(n - 1, max(0, int(round((x - cx0) / q))))
        j = min(n - 1, max(0, int(round((y - cy0) / q))))
        # file rows are the east index, columns the north index (checked: nursery plateau 900, orchid court -700)
        return grid[j, i]

    cyl = np.array([(c[0], c[1], c[2], c[3], c[4]) for c in cylinders(dress, kit, veg)])
    names = [c[5] for c in cylinders(dress, kit, veg)]

    def hidden_by(x, y):
        z = gz(x, y) + 90.0                       # a soldier's chest
        d = x - cyl[:, 0]                          # the part stands this far south of the point
        lat = np.abs(cyl[:, 1] - y)
        r = cyl[:, 2]
        near, far = np.maximum(d - r, 0.0), d + r
        lo, hi = z + near * TAN, z + far * TAN
        hit = (far > 30.0) & (lat < r) & (hi > cyl[:, 3]) & (lo < cyl[:, 4])
        idx = np.nonzero(hit)[0]
        return names[idx[0]] if len(idx) else None

    lines = []
    spots = [("Potting HQ", layout["starts"]["potting"]), ("Shipping HQ", layout["starts"]["shipping"])]
    spots += [(c["label"] + " (capture)", (c["x"], c["y"])) for c in layout["captures"]]
    spots += [(lab, pt) for lab, pt, _ in layout["probes"]]
    for f in layout["features"]:
        if f["kind"] == "ramp":
            spots.append((f["id"] + " foot", f["points"][0]))
            spots.append((f["id"] + " head", f["points"][-1]))
        elif f["kind"] == "gate":
            spots.append((f["id"] + " (gate)", f["points"][0]))
    spots += [("node " + nd["label"], (nd["x"], nd["y"])) for nd in layout["nodes"]]
    assert abs(gz(15400.0, -13500.0) - 900.0) < 1.0 and abs(gz(-25300.0, -19900.0) + 700.0) < 1.0, "height lookup"
    # the specimen: walkable ground north of the trunk (outside the root mass), where its crowns could hide units
    from shapely.geometry import Point, Polygon
    root = Polygon([r for r in layout["regions"] if r["id"] == "root_mass"][0]["points"])
    sx_, sy_ = [f for f in layout["features"] if f["id"] == "specimen"][0]["points"][0]
    tot = hid_ = 0
    by_s = Counter()
    for dx in range(0, 4001, 200):
        for dy in range(-2600, 2601, 200):
            pt = (sx_ + dx, sy_ + dy)
            if root.buffer(100.0).contains(Point(pt)):
                continue
            tot += 1
            h = hidden_by(*pt)
            if h:
                hid_ += 1
                by_s[h.replace("SM_", "")] += 1
    lines.append("specimen: ground up to 40 m north of the trunk, outside the root mass: %d of %d cells hidden %s" % (
        hid_, tot, dict(by_s)))
    worst = []
    for label, (px, py) in spots:
        total, hid, by = 0, 0, Counter()
        for dx in range(-600, 601, 200):
            for dy in range(-600, 601, 200):
                total += 1
                h = hidden_by(px + dx, py + dy)
                if h:
                    hid += 1
                    by[h.replace("SM_", "")] += 1
        frac = hid / total
        worst.append((frac, label, by))
    worst.sort(key=lambda w: -w[0])
    lines.append("hidden share of a 12 x 12 m patch round each spot (default camera, 65 degrees), worst first")
    for frac, label, by in worst:
        if frac > 0.0:
            lines.append("  %3.0f %%  %-32s %s" % (frac * 100.0, label, ", ".join("%s %d" % kv for kv in by.most_common(3))))
    lines.append("  %d of %d spots have nothing hidden" % (sum(1 for w in worst if w[0] == 0.0), len(worst)))
    # whole play area, 4 m grid
    half = layout["bounds"]["half"] if isinstance(layout.get("bounds"), dict) and "half" in layout["bounds"] else 30600.0
    total, hid, by = 0, 0, Counter()
    for x in np.arange(-half + 200.0, half, 400.0):
        for y in np.arange(-half + 200.0, half, 400.0):
            total += 1
            h = hidden_by(float(x), float(y))
            if h:
                hid += 1
                by[h.replace("SM_", "")] += 1
    lines.append("play area on a 4 m grid: %.1f %% hidden (%d of %d cells; blocked ground included)" % (100.0 * hid / total, hid, total))
    for k, v in by.most_common(12):
        lines.append("  %-36s %5d cells (%.2f %%)" % (k, v, 100.0 * v / total))
    text = "\n".join(lines)
    open(ROOT + "occlusion.txt", "w").write(text + "\n")
    print(text)


if __name__ == "__main__":
    main()
