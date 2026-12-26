"""Round 7, outer bands and the visible edge of play: a back street with house fronts, a bank of rubble at the line where units stop.

Called at the end of paris_dress_gen.main(), after every other piece, with its own random numbers: the rest of the city stays where it is.
PARIS_BACK = trial | all.  What it takes away or moves goes to moved_r7.json, because fires and sounds of other teams may stand there.
"""
import math
import os

import numpy as np

import paris_dress_gen as dg
import paris_terrain_gen as tg
from paris_terrain_gen import noise, smoothstep

MODE = os.environ.get("PARIS_BACK", "")
HALF = 540.0                                                                  # cm from the middle to the house side of the pavement: 7.3 m of carriageway, 1.7 m of pavement on each side
ALL = {"back_n": dict(pts=[(18700.0, -900.0), (18950.0, 1500.0), (19150.0, 4600.0), (18950.0, 8700.0)], houses=1.0),      # houses: which side the closed row stands on, always the outer one
       "back_n2": dict(pts=[(18850.0, 14600.0), (19000.0, 18900.0)], houses=1.0),
       "back_s1": dict(pts=[(-19000.0, -28000.0), (-19050.0, -20500.0), (-20200.0, -16500.0), (-20250.0, -12500.0), (-19300.0, -9000.0), (-19200.0, -5500.0)], houses=-1.0),
       "back_s2": dict(pts=[(-20700.0, -1800.0), (-20750.0, 3000.0), (-20500.0, 6900.0), (-20600.0, 10700.0)], houses=-1.0),
       "back_s3": dict(pts=[(-20800.0, 19800.0), (-20650.0, 24000.0), (-20800.0, 28500.0)], houses=-1.0)}
STREETS = ALL if MODE == "all" else {"back_n": ALL["back_n"]} if MODE == "trial" else {}
# axis 0: the line x = at, from y0 to y1.  axis 1: the line y = at, from x0 to x1
EDGES = [dict(axis=0, at=22500.0, run=(-2500.0, 10500.0))] if MODE == "trial" else \
    [dict(axis=0, at=a, run=(-35600.0, 35600.0)) for a in (22500.0, -22500.0)] + [dict(axis=1, at=a, run=(-22300.0, 22300.0)) for a in (35000.0, -35000.0)] if MODE == "all" else []
LOW_SIDE = ("H_F7_Stub8", "H_F8_Stub14", "H_P2_PartyWallLow", "H_B3_ShellLow")       # between the camera and the street: nothing that hides a tank


def build(dress):
    if not MODE:
        return "off"
    g, moved, old_rng = dress.g, dress.moved, dress.rng
    dress.rng = rng = np.random.default_rng(1907)
    g.back_lines = [s["pts"] for s in STREETS.values()]
    report = {}
    for name, s in STREETS.items():
        report[name] = _street(dress, name, s, rng, moved)
    for e in EDGES:
        report["edge %s %d" % ("xy"[e["axis"]], e["at"])] = _edge(dress, e, rng)
    dress.rng = old_rng
    report["taken away"] = len(moved)
    return report


def _street(dress, name, s, rng, moved):
    g, pts = dress.g, s["pts"]
    d = g.dist_line(pts)
    zone = (d < 3000.0) & g.inside
    gone = [e for e in dress.ruins if e["kind"] in ("block", "plot") and zone[dress.rc(e["x"], e["y"])]]
    ids = {id(e) for e in gone}
    dress.ruins = [e for e in dress.ruins if id(e) not in ids]
    spots = {(e["x"], e["y"]) for e in gone}
    dress.feet = [f for f in dress.feet if (f[1], f[2]) not in spots]
    lost = [a for a in dress.actors if a["kind"] in ("Heaps", "Trees", "Wrecks") and d[dress.rc(a["x"], a["y"])] < (2900.0 if a["kind"] == "Heaps" else 1300.0)]
    dress.actors = [a for a in dress.actors if a not in lost]
    moved += [{"what": e.get("piece") or e["bp"].rsplit("/", 1)[1], "old": [e["x"], e["y"]], "new": None} for e in gone + lost]
    # the grid of taken ground again, without the pieces that went
    dress.used[zone] = dress.ruin_mask[zone] = False
    for e in dress.ruins:
        dress.take(e["x"], e["y"], *dg.KIT[e["piece"]], e["yaw"])
    for a in dress.actors:
        if a["kind"] != "Street":
            dress.take(a["x"], a["y"], 230, 230, a["yaw"], ruin=False)
    # the ground: a street is flat across, the old craters stay as dents in it
    flat = tg.box_blur(tg.box_blur(g.Z, 6), 6)
    w = 0.80 * smoothstep(HALF + 260.0, HALF - 40.0, d) * (g.d_out < 0.0)
    g.Z = g.Z * (1.0 - w) + flat * w
    g.road_out = np.minimum(g.road_out, d - HALF)
    frayed = d + 90.0 * noise(731, 6.0) + 60.0 * noise(732, 2.5)
    g.carriage = np.maximum(g.carriage, 0.8 * smoothstep(400.0, 300.0, frayed))
    g.sidewalk = np.maximum(g.sidewalk, 0.7 * smoothstep(HALF + 60.0, HALF - 60.0, frayed))
    keep = dress.no_go | (g.road_out < 0.0) | (g.river_dist < 4300.0) | (g.d_out > -250.0)

    level, dress.level = dress.level, []
    line, fronts = dg.resample(pts, 100.0), []
    names = list(dg.SIDE_FRONTS)
    weights = np.array([dg.SIDE_FRONTS[n] for n in names])
    k, run = 0, 0.0
    while k < len(line) - 5:                                                       # the closed side: fronts wall to wall, 8 m open after every 45 m for tanks
        if run > 4500.0:
            k, run = k + 9, 0.0
            continue
        for i in np.argsort(-weights * rng.random(len(names))):
            hx, hy = dg.KIT[names[i]]
            mid = k + int(round(hy / 100.0))
            if mid >= len(line):
                continue
            at, t = line[mid]
            n = np.array([-t[1], t[0]])
            n = n if n[0] * s["houses"] > 0 else -n
            q, yaw = at + n * (HALF + 40.0 + hx), math.degrees(math.atan2(-n[1], -n[0]))
            if dress.same_near(names[i], q[0], q[1], 2200.0) or not dress.free(q[0], q[1], hx, hy, yaw, -35.0, keep):
                continue
            dress.ruin(names[i], q[0], q[1], yaw, "front")
            fronts.append(dress.ruins[-1])
            k, run = mid + int(hy / 100.0) + 1, run + 2.0 * hy
            break
        else:
            k, run = k + 2, max(run - 200.0, 0.0)
    behind = dress.backs(fronts)
    outside = [e for e in dress.ruins if e["kind"] == "back" and not g.inside[dress.rc(e["x"], e["y"])]]
    dress.ruins = [e for e in dress.ruins if e not in outside]
    dress.feet = [f for f in dress.feet if (f[1], f[2]) not in {(e["x"], e["y"]) for e in outside}]
    low, k = 0, 6
    while k < len(line) - 5:                                                       # the other side: what is left of garden walls and sheds, at least 9 m between two
        at, t = line[k]
        n = np.array([-t[1], t[0]])
        n = -n if n[0] * s["houses"] > 0 else n
        piece = str(rng.choice(LOW_SIDE, p=(0.32, 0.32, 0.16, 0.20)))
        hx, hy = dg.KIT[piece]
        q, yaw = at + n * (HALF + 60.0 + hx + float(rng.uniform(0, 260))), math.degrees(math.atan2(-n[1], -n[0])) + float(rng.normal(0.0, 4.0))
        if not dress.same_near(piece, q[0], q[1], 2200.0) and dress.free(q[0], q[1], hx, hy, yaw, 60.0, keep):
            dress.ruin(piece, q[0], q[1], yaw, "block")
            low, k = low + 1, k + int(2.0 * hy / 100.0) + int(rng.integers(9, 15))
        else:
            k += 3
    dress.seat()
    dress.level = level + dress.level
    for j, (at, t) in enumerate(dg.resample(pts, 2700.0)[1:]):                      # few lamps, one car per 50 m at the kerb: every one is an actor
        side = 1.0 if j % 2 else -1.0
        n = np.array([-t[1], t[0]]) * side
        face = math.degrees(math.atan2(-n[1], -n[0]))
        q = at + n * 455.0
        if dress.play[dress.rc(*q)]:
            dress.street(("LampSingle", "LampSingle_Bent")[j % 2], q, face + float(rng.uniform(-15, 15)))
            if j % 2 == 0:
                q = at - n * 330.0 + t * 1100.0
                dress.street(("CarSaloon", "CarVan", "CarSmall")[j // 2 % 3], q, math.degrees(math.atan2(t[1], t[0])) + float(rng.uniform(-22, 22)), 130.0)
    return "%d fronts, %s behind them, %d low walls; taken away %d" % (len(fronts), behind, low, len(gone) + len(lost))


def _edge(dress, e, rng):
    """The bank stands 3 to 9 m outside the line and is higher than a tank; it is open only where a road leaves, and there lies a barricade.  Seen only, no collision."""
    g, (r0, r1), axis, sg = dress.g, e["run"], e["axis"], math.copysign(1.0, e["at"])
    across, length = (g.X, g.Y) if axis == 0 else (g.Y, g.X)
    spot = lambda o, a: (e["at"] + sg * o, a) if axis == 0 else (a, e["at"] + sg * o)       # o: cm outside the line, a: along it
    out = across * sg - abs(e["at"])
    along = smoothstep(r0 - 900.0, r0, length) * smoothstep(r1 + 900.0, r1, length)
    gap = np.full(tg.SHAPE, 1e9)
    for line in g.exits:
        gap = np.minimum(gap, g.dist_line(line))
    river = smoothstep(4700.0, 5300.0, g.river_dist)
    marks, k = [(r0 - 2000.0, 0.0)], 0                                             # the bank steps out by 5 to 10 m and in again, every 25 to 60 m
    while marks[-1][0] < r1 + 2000.0:
        k += 1
        o = float(rng.uniform(500.0, 1000.0)) if k % 2 else float(rng.uniform(0.0, 150.0))
        length0 = float(rng.uniform(2500.0, 6000.0) if k % 2 else rng.uniform(2200.0, 4500.0))
        marks += [(marks[-1][0] + 900.0, o), (marks[-1][0] + 900.0 + length0, o)]
    back = lambda a: np.interp(a, [m[0] for m in marks], [m[1] for m in marks])
    ridge = np.exp(-((out - back(length) - 720.0 - 130.0 * noise(741, 9.0)) / 270.0) ** 2) * (out > 120.0)
    g.Z += 210.0 * (1.0 + 0.35 * noise(742, 5.0)) * ridge * along * smoothstep(700.0, 1100.0, gap) * river
    dark = smoothstep(150.0, 500.0, out) * smoothstep(9000.0, 7000.0, out) * along * river
    g.edge_dark = np.maximum(g.edge_dark, dark) if g.edge_dark is not None else dark
    mesh = dg.HAUS + "Meshes/SM_ParisHaus_"
    face = {(0, 1): 180.0, (0, -1): 0.0, (1, 1): -90.0, (1, -1): 90.0}[(axis, int(sg))]                 # a front that looks into the play area
    made, a, last = [], r0, ""
    while a < r1:
        o = float(rng.uniform(620.0, 860.0)) + float(back(a))
        if g.at(gap, *spot(o, a)) > 950.0 and g.at(g.river_dist, *spot(o, a)) > 5000.0:
            r = rng.random()
            kind = "bed" if r < 0.30 else "house" if r < 0.50 else "wall" if r < 0.82 else "heap"
            kind = "wall" if kind == last and kind != "wall" else kind
            last = kind
            if kind == "bed":
                # not Berlin's debris bed: it is a flat sheet, and on the bank its straight edges stood in the air
                made.append([mesh + ("Heap_S", "Heap_Zinc", "Heap_L")[len(made) % 3], *spot(o, a), float(rng.uniform(0, 360)), float(rng.uniform(1.0, 1.35)), 55.0])
            elif kind == "house":
                made.append([mesh + "B2_CollapsedBlock", *spot(o + 250.0, a), face + float(rng.normal(0.0, 14.0)), 1.0, float(rng.uniform(60.0, 170.0))])
            elif kind == "wall":                                                    # still stands on the bank, its long side along the line
                made.append([mesh + str(rng.choice(["F8_Stub14", "F7_Stub8", "F5_FacadeLow12"])), *spot(o + 160.0, a), face + float(rng.normal(0.0, 9.0)), 1.0, float(rng.uniform(90.0, 230.0))])
            else:
                made.append([mesh + "Heap_L", *spot(o, a), float(rng.uniform(0, 360)), float(rng.uniform(0.9, 1.3)), float(rng.uniform(40.0, 90.0))])
        a += float(rng.uniform(470.0, 760.0))
    tall, tries = [], 0                                                            # two or three houses still stand to the third floor behind the bank, each at a place where it steps out
    while len(tall) < (3 if r1 - r0 > 50000.0 else 2) and tries < 400:
        tries += 1
        a = float(rng.uniform(r0 + 1500.0, r1 - 1500.0))
        o = float(back(a)) + 1900.0
        if g.at(gap, *spot(o, a)) < 2300.0 or g.at(g.river_dist, *spot(o, a)) < 6500.0 or any(abs(a - b) < 9000.0 for b in tall):
            continue
        tall.append(a)
        made.append([mesh + ("F1_FacadeWhole16", "F3_Facade20", "F2_Facade12")[len(tall) - 1], *spot(o, a), face + float(rng.normal(0.0, 4.0)), 1.0, 15.0])
        made.append([mesh + "F5_FacadeLow12", *spot(o + 60.0, a + 1550.0), face + float(rng.normal(0.0, 4.0)), 1.0, 15.0])
    closed = 0
    for line in g.exits:                                                           # across the road that leaves: paving stones
        for at, t in dg.resample(np.asarray(line, float), 50.0):
            if at[axis] * sg > abs(e["at"]) + 430.0 and r0 < at[1 - axis] < r1:
                if at[axis] * sg < abs(e["at"]) + 1500.0:
                    n, yaw = np.array([-t[1], t[0]]), math.degrees(math.atan2(t[1], t[0]))
                    for u in (-640.0, -210.0, 220.0, 650.0):
                        q = at + n * u + t * float(rng.uniform(-60, 60))
                        made.append([dg.ENV + "Paris/Streets/Meshes/SM_Paris_PavingBarricade", q[0], q[1], yaw + float(rng.normal(0.0, 7.0)), 1.0, -25.0])
                    closed += 1
                break
    made = [[m, round(float(x)), round(float(y)), round(yaw, 1), round(s, 2), round(sink)] for m, x, y, yaw, s, sink in made]
    # paid for with pieces that lie more than 300 m from the middle, the farthest first
    far = sorted((b for b in dress.backdrop if abs(b[1]) > 30000.0 and "Footprints" not in b[0]), key=lambda b: -max(abs(b[1]), abs(b[2])))[:len(made)]
    ids = {id(b) for b in far}
    dress.backdrop = [b for b in dress.backdrop if id(b) not in ids] + made
    return "%d pieces, %d tall houses, %d roads closed, %d far pieces given up" % (len(made), len(tall), closed, len(far))


def far_life(dress):
    """Round 8: what lies in the streets of the ruined blocks outside, so the city goes on: heaps at the kerbs, stumps in rows, wrecked cars, lamps.  Seen only, no
    collision; as many pieces beyond 300 m are given up."""
    g, rng = dress.g, np.random.default_rng(1976)
    x0, dx, y0, dy = g.BELT_GRID
    haus, street = dg.HAUS + "Meshes/SM_ParisHaus_", dg.ENV + "Paris/Streets/Meshes/SM_Paris_"
    gap = np.full(tg.SHAPE, 1e9)
    for line in g.exits:
        gap = np.minimum(gap, g.dist_line(line))
    solid = [(b[1], b[2]) for b in dress.backdrop if "Footprints" not in b[0] and "Heap" not in b[0]]
    made = []

    def put(mesh, x, y, yaw, scale, sink, room):
        if g.at(g.d_out, x, y) < 1300.0 or g.at(g.d_out, x, y) > 7500.0 or g.at(gap, x, y) < 1000.0 or g.at(g.river_dist, x, y) < 5600.0:
            return False
        if any(abs(x - a) + abs(y - b) < room for a, b in solid) or any(abs(x - e[1]) + abs(y - e[2]) < 0.5 * room for e in made):
            return False
        made.append([mesh, round(x), round(y), round(yaw, 1), round(scale, 2), round(sink)])
        return True

    lines = [(0, x0 + dx * (i + 0.5)) for i in range(23)] + [(1, y0 + dy * (i + 0.5)) for i in range(24)]
    for axis, at in lines:                                                         # axis 0: a street along Y at this x
        trees = rng.random() < 0.45
        s = -42000.0 + float(rng.uniform(0, 900))
        while s < 42000.0:
            side = 1.0 if rng.random() < 0.5 else -1.0
            o = at + side * float(rng.uniform(430.0, 640.0))
            x, y = (o, s) if axis == 0 else (s, o)
            r = rng.random()
            if trees and r < 0.55:
                put(street + str(rng.choice(["TreeStump", "TreeStump", "TreeDead"])), x, y, float(rng.uniform(0, 360)), float(rng.uniform(0.85, 1.15)), 5.0, 500.0)
            elif r < 0.72:
                put(dg.ENV + "Paris/Terrain/Meshes/SM_Paris_RoofFall_" + str(rng.choice(["A", "A", "B"])) if rng.random() < 0.28 else haus + str(rng.choice(["Heap_S", "Heap_S", "Heap_L", "Heap_Zinc"])), x, y, float(rng.uniform(0, 360)), float(rng.uniform(0.8, 1.5)), 40.0, 650.0)
            elif r < 0.84:
                along = (90.0 if axis == 0 else 0.0) + float(rng.normal(0.0, 25.0))
                m = at + side * float(rng.uniform(80.0, 240.0))
                put(street + str(rng.choice(["Remnant_Car", "CarSaloon", "Remnant_Iron"])), *((m, s) if axis == 0 else (s, m)), along, 1.0, 6.0, 420.0)
            elif r < 0.90:
                put(street + "LampSingle_Bent", x, y, float(rng.uniform(0, 360)), 1.0, 5.0, 350.0)
            near = g.at(g.d_out, *((at, s) if axis == 0 else (s, at)))                 # what the camera sees best lies in the first 35 m behind the bounds
            s += float(rng.uniform(420.0, 1000.0) if 0.0 < near < 3500.0 else rng.uniform(900.0, 2100.0))
    seine = dg.ENV + "Paris/Seine/Meshes/SM_PSeine_"                                # the two empty arms of the river: something lies on the mud, so its crack pattern does not run on
    for y, off, mesh, turn, sink in ((-32200.0, 1250.0, "ExcursionBoat", 24.0, 22.0), (-29900.0, -1500.0, "Trunk_A", 60.0, -14.0), (-34300.0, -1300.0, "Trunk_B", 115.0, -14.0), (-30900.0, 1900.0, "Anchor", 200.0, -16.0),
                                     (32700.0, -1350.0, "Barge_Bow", 205.0, 35.0), (30400.0, 1300.0, "Trunk_B", 20.0, -14.0), (34600.0, 1200.0, "Trunk_A", 140.0, -14.0)):
        a, b = dress.river_x(y - 400.0), dress.river_x(y + 400.0)
        made.append([seine + mesh, round(dress.river_x(y) + off), round(y), round(math.degrees(math.atan2(800.0, b - a)) + turn, 1), 1.0, round(sink)])
    far = sorted((b for b in dress.backdrop if abs(b[1]) > 30000.0 and "Footprints" not in b[0]), key=lambda b: -max(abs(b[1]), abs(b[2])))[:len(made)]
    ids = {id(b) for b in far}
    dress.backdrop = [b for b in dress.backdrop if id(b) not in ids] + made
    return "%d pieces, %d far pieces given up" % (len(made), len(far))
