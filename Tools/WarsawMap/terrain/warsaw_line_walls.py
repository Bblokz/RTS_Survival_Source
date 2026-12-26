"""Closes the building line between the houses of the package Tenements with its low street walls (Saved/Warsaw/tenements/line_table.json): broken ground floors, party
walls, cellars, gates and heaps on the line of the house fronts, both sides of the avenues. A 10 m gap for tanks stays at the latest every 34 m where the lot is not solid
anyway, no wall stands on a way of the nav table. Called by warsaw_dress_gen.py after correct(); own dice, so nothing else moves."""
import json
import math
import os

import numpy as np
from scipy import ndimage

import warsaw_terrain_gen as tg

SIDES = (("rd_marsz", 11.0), ("rd_westav", 7.6), ("rd_jeroz", 11.0), ("rd_royal", 7.6), ("rd_targowa", 11.0), ("rd_senat", 7.6))
ROW = ("Front12_A", "Party", "Cellar", "Front8_B", "Heap", "Gate", "Front8_A", "Party", "Front12_B", "Heap")
COLOURS = ("Ochre", "PinkGrey", "GreenGrey", "Grey", "Cream")
RUN, GAP = 3400.0, 1050.0


def build(dress, resample):
    g, rng = dress.g, np.random.default_rng(65)
    with open(os.path.join(tg.ROOT, "Saved", "Warsaw", "tenements", "line_table.json"), encoding="utf-8-sig") as handle:
        kit = json.load(handle)["pieces"]
    trees = np.zeros(tg.SHAPE, dtype=bool)
    for e in dress.actors:
        if e["kind"] == "Trees":
            sl, m = dress.cells(e["x"], e["y"], 120.0, 120.0, 0.0)
            trees[sl] |= m
    ways = np.zeros(tg.SHAPE, dtype=bool)
    with open(os.path.join(tg.OUT, "nav_ways.json")) as handle:                            # every tested way of every class of vehicle keeps its room
        for route in json.load(handle)["routes"].values():
            for cls, e in route.items():
                if cls != "infantry" and e:
                    ways |= g.dist_line(np.array(e["way"], float)[:, :2]) < 560.0
    base = (dress.used & ~trees) | dress.tight | dress.package_ground | ways | (g.bed_w > 0.0) | ((g.esc_s > 0.0) & (g.esc_s < 1.0)) | g.raised | (g.d_out > -100.0) | dress.their_ground
    line, report, walls = [], {}, np.zeros(tg.SHAPE, dtype=bool)
    for rid, half in SIDES:
        pts = np.array([p for p, _ in resample(g.roads[rid][0], 100.0)])
        pts = np.stack([ndimage.gaussian_filter1d(pts[:, k], 4.0, mode="nearest") for k in (0, 1)], 1)
        tan = np.gradient(pts, axis=0)
        tan /= np.linalg.norm(tan, axis=1)[:, None]
        others = np.zeros(tg.SHAPE, dtype=bool)
        for q, (way, width, _) in g.roads.items():
            if q != rid:
                others |= g.dist_line(way) < width / 2.0 + 350.0
        shut = base | others
        for side in (-1.0, 1.0):
            nrm = np.stack([-tan[:, 1], tan[:, 0]], 1) * side
            front = np.full(len(pts), np.nan)                                              # where the houses of this side stand
            for d in np.arange(half * 100.0 + 1600.0, half * 100.0 + 50.0, -50.0):
                at = pts + nrm * d
                front = np.where([bool(g.at(dress.house_mask, *p)) for p in at], d, front)
            known = np.nonzero(~np.isnan(front))[0]
            if len(known) < 10:
                continue
            closed = ndimage.binary_dilation(~np.isnan(front), iterations=1)
            where = np.interp(np.arange(len(pts)), known, front[known])
            where = np.clip(ndimage.gaussian_filter1d(where, 6.0, mode="nearest"), half * 100.0 + 220.0, half * 100.0 + 1300.0)
            k, turn, run, first, last = 0, int(rng.integers(0, len(ROW))), 0.0, len(line), ""
            while k < len(pts) - 1:
                if closed[k]:
                    k, run = k + 1, 0.0
                    continue
                done = False
                for step in range(4):                                                      # the next piece of the row that fits here
                    name = ROW[(turn + step) % len(ROW)]
                    piece = kit[name]
                    long_, b = float(piece["along_the_line"]), piece["bounds"]
                    mid, end = k + int(round(long_ / 200.0)), k + int(long_ / 100.0)
                    if name == last or end >= len(pts) or closed[k:end + 1].any():
                        continue
                    p = pts[mid] + nrm[mid] * where[mid]
                    yaw = math.degrees(math.atan2(-nrm[mid][1], -nrm[mid][0]))
                    a = math.radians(yaw)
                    c = p + np.array([math.cos(a), math.sin(a)]) * (b[0] + 60.0) / 2.0
                    sl, m = dress.cells(c[0], c[1], (60.0 - b[0]) / 2.0, long_ / 2.0, yaw)
                    if not m.any() or (shut[sl] & m).any() or (walls[sl] & m).sum() > 3 or float(np.ptp(g.Z[sl][m])) > 130.0:
                        continue
                    if run + long_ > RUN and not dress.solid[sl][m].all():
                        continue
                    line.append([name, round(float(p[0]), 1), round(float(p[1]), 1), round(float(g.Z[sl][m].min()), 1), round(yaw + float(rng.uniform(-1.2, 1.2)), 1),
                                 round(float(rng.uniform(0.96, 1.04)), 3), COLOURS[int(rng.integers(0, 5))] if rng.random() < 0.5 else piece["colour"]])
                    walls[sl] |= m
                    k, turn, run, last, done = end, turn + step + 1, run + long_, name, True
                    break
                if not done:
                    k, run = (k + int(GAP / 100.0), 0.0) if run >= RUN - 1300.0 else (k + 1, run)
            inside = np.array([bool(g.at(g.inside, *p)) for p in pts])
            covered = sum(kit[e[0]]["along_the_line"] for e in line[first:]) / 100.0
            houses = float((closed & inside).sum())
            report["%s %s" % (rid, "left" if side < 0 else "right")] = "%d pieces, houses %d%%, with walls %d%%" % (len(line) - first, 100 * houses / inside.sum(), 100 * (houses + covered) / inside.sum())
    dress.used |= walls
    dress.actors = [e for e in dress.actors if e["kind"] != "Trees" or not g.at(walls, e["x"], e["y"])]
    for k, v in report.items():
        print("building line", k, v)
    return line
