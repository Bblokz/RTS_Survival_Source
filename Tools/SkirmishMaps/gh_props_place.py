"""Greenhouse room props (owner 2026-12-11: "Implement each in unreal and place them in the map; you can make space
for them by removing small props where needed").

A generator pass for gh_terrain_gen.Gen: `place(g)` runs after the trade groups and before the plants, so the plants
keep off the props and every rebuild of the dress keeps them. The ten props of gh_props_build.py (Blender
export_props_ue.py) stand in the rooms whose trade they belong to, massed next to each other on open ground (single
pieces at the foot of the 20 m walls do not read from the game camera). Breakable ones are dress actors (step_cover
spawns them, folder Props); the soil hopper and the water tank have no Blueprint and are instanced meshes with
collision and a nav box.

Space: where a prop's footprint lands on small loose dressing (glass shards, hexagon panes, seed beds, standpipes,
fallen roof glass) those pieces are taken out of the dress. Nothing that collides with units, no wall, kerb, path,
cover wall or trade piece is ever removed.
"""
import json
import math
import os
import random

from shapely.geometry import Point, Polygon, box
from shapely.ops import unary_union

PROPS_JSON = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Greenhouse/Props/props_ue.json"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Greenhouse/Props/"
STATIC = ("SoilHopper", "WaterTank")
FOLDER = "Props"
# room -> props laid as one group, in order (each next to the ones before it)
PLAN = [
    ("potting_hall", ["SoilHopper", "PotPallets", "PeatSacks", "PotPallets"]),
    ("shipping_hall", ["PalletRack", "SaplingCrates", "PalletRack"]),
    ("nursery_gallery", ["Trolleys", "SaplingCrates", "Trolleys"]),
    ("propagation_lab", ["WardianCases", "WardianCases"]),
    ("orchid_court", ["WaterTank", "WardianCases"]),
    ("boiler_wing", ["HeatingPipes", "WaterTank", "HeatingPipes"]),
    ("fern_ravine", ["GardenClutter", "PeatSacks"]),
    ("dome", ["PeatSacks", "GardenClutter", "PotPallets", "Trolleys"]),
]
# loose dressing a prop may push out of the dress (no collision, or crushable roof glass)
REMOVABLE = ("SM_GH_Debris_Glass_", "SM_GH_GlassTile_", "SM_GH_SeedBed", "SM_GH_Standpipe", "SM_GH_Plaque")
WALL_GAP = 600.0          # from tall walls: a prop at a wall's foot is lost in its shadow
PIECE_GAP = 280.0         # from other room pieces, beds and cover walls: a tank still passes between
OWN_GAP = (120.0, 420.0)  # between the props of one group: close enough to read as one group
SLOPE = 25.0


def _load():
    return json.load(open(PROPS_JSON))


def footprint(info, x, y, yaw_deg):
    mn, mx = info["min_cm"], info["max_cm"]
    c, s = math.cos(math.radians(yaw_deg)), math.sin(math.radians(yaw_deg))
    return Polygon([(x + a * c - b * s, y + a * s + b * c) for a, b in
                    ((mn[0], mn[1]), (mx[0], mn[1]), (mx[0], mx[1]), (mn[0], mx[1]))])


def place(g, verbose=True):
    if not os.path.exists(PROPS_JSON):
        return
    import gh_terrain_gen as T
    info = {k.replace("SM_GHP_", ""): v for k, v in _load().items()}
    rng = random.Random("gh:ghprops")
    walls = unary_union([T.LineString([(a, b), (c, d)]).buffer(hy) for a, b, c, d, hy in g.runs])
    hard = g.prop_block(T.START_CLEAR + 150.0, areas=False)
    hard = unary_union([hard] + [Point(x, y).buffer(500.0) for _l, (x, y), _v in g.probes()] +
                       [T.LineString(p["points"]).buffer(p["width"] / 2.0 + 300.0) for p in g.spec["paths"]
                        if p["kind"] in ("road", "lane")])
    removable_actor = [i for i, a in enumerate(g.actors) if a.get("folder") == "RoofGlass"]
    solid = [a for a in g.areas]                                    # room pieces, beds, cover walls, pools
    solid_u = unary_union(solid)
    dome = g.poly("dome")
    mine = []                                                       # (name, poly)
    report = []
    for room, names in PLAN:
        rpoly = g.poly(room)
        if room != "dome":
            rpoly = rpoly.difference(dome.buffer(300.0))
        field = rpoly.buffer(-300.0).difference(hard).difference(walls.buffer(WALL_GAP))
        if field.is_empty:
            report.append((room, "no open floor"))
            continue
        groups = [unary_union(fp) for r_, fp in getattr(g, "groups", []) if r_ == room]
        anchor = unary_union(groups) if groups else None
        x0, y0, x1, y1 = field.bounds
        step = 100.0
        cands = [(x, y) for x in T.np.arange(x0, x1, step) for y in T.np.arange(y0, y1, step) if field.contains(Point(x, y))]
        placed_here = []
        for n in names:
            if n not in info:
                continue
            ref = unary_union([q for _n, q, *_ in placed_here]) if placed_here else anchor
            if ref is not None:
                order = sorted(cands, key=lambda q: abs(ref.distance(Point(q)) - (600.0 if placed_here else 1200.0)))
            else:
                cx, cy = field.centroid.x, field.centroid.y
                order = sorted(cands, key=lambda q: (q[0] - cx) ** 2 + (q[1] - cy) ** 2)
            got = None
            for (x, y) in order[:6000]:
                for yaw in (0.0, 90.0, 30.0, 120.0, 60.0, 150.0):
                    fp = footprint(info[n], x, y, yaw)
                    if not field.contains(fp):
                        continue
                    if solid_u.distance(fp) < PIECE_GAP:
                        continue
                    if any(q.distance(fp) < (OWN_GAP[0] if any(q is p[1] for p in placed_here) else 500.0) for _n, q, *_ in mine):
                        continue
                    if placed_here and min(q.distance(fp) for _n, q, *_ in placed_here) > OWN_GAP[1]:
                        continue
                    zs = [g.z(a, b) for a, b in fp.exterior.coords]
                    if max(zs) - min(zs) > SLOPE:
                        continue
                    got = (x, y, yaw, fp, min(zs))
                    break
                if got:
                    break
            if not got:
                report.append((room, "%s: no spot" % n))
                continue
            x, y, yaw, fp, z = got
            # make space: loose dressing under the footprint goes
            cut = fp.buffer(80.0)
            before = len(g.inst)
            g.inst[:] = [e for e in g.inst if not (e["mesh"].rsplit("/", 1)[1].startswith(REMOVABLE) and cut.contains(Point(e["x"], e["y"])))]
            gone = before - len(g.inst)
            rm = [i for i in removable_actor if g.actors[i] is not None and cut.contains(Point(g.actors[i]["x"], g.actors[i]["y"]))]
            for i in rm:
                g.actors[i] = None
            label = "GHP_%s_%s_%d" % (n, room.split("_")[0], len(placed_here))
            if n in STATIC:
                g.add(HOME + "SM_GHP_" + n, x, y, yaw, z=z)
                mn, mx = info[n]["min_cm"], info[n]["max_cm"]
                c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
                cxl, cyl = (mn[0] + mx[0]) / 2.0, (mn[1] + mx[1]) / 2.0
                wx, wy = mx[0] - mn[0], mx[1] - mn[1]
                cx, cy = x + cxl * c - cyl * s, y + cxl * s + cyl * c
                g.navbox(cx - c * wx / 2, cy - s * wx / 2, cx + c * wx / 2, cy + s * wx / 2, wy / 2.0, z - 300.0, z + mx[2] + 150.0)
            else:
                g.actors.append({"bp": HOME + "BP_GHP_" + n, "x": round(x, 1), "y": round(y, 1), "z": round(z, 1),
                                 "yaw": round(yaw % 360.0, 2), "scale": [1.0, 1.0, 1.0], "folder": FOLDER, "label": label})
            g.areas.append(fp)
            solid_u = solid_u.union(fp)
            for a, b in list(fp.exterior.coords)[:-1] + [(fp.centroid.x, fp.centroid.y)]:
                g.plant_spots.append((a, b, 150.0))
            entry = (n, fp, yaw)
            placed_here.append(entry)
            mine.append(entry)
            report.append((room, "%s at %.0f, %.0f yaw %.0f (removed %d loose pieces, %d roof glass)" % (n, x, y, yaw, gone, len(rm))))
    g.actors[:] = [a for a in g.actors if a is not None]
    g.ghp_props = [(n, fp) for n, fp, _y in mine]
    if verbose:
        for room, text in report:
            print("ghp props %-16s %s" % (room, text))
        print("ghp props placed %d of %d" % (len(mine), sum(len(n) for _r, n in PLAN)))
    return report
