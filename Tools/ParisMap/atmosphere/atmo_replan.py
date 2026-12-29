"""Terrain built the houses again: which fires and smokes lose their house, and where do they go?   Plain python, no editor, writes nothing under Content.
    python atmo_replan.py <old gen folder> <new gen folder>      e.g. gen_r6 gen_r7a  (folders of Saved/Paris/terrain)
Reads what is placed for the old houses: atmo_spots.json when it was made for them, else placed_round6b.json (the first placement, 25 Dec).  A fire or smoke whose house stays keeps its place, one whose house moved goes along with it,
one whose house is gone gets the nearest fitting house or heap, by the same rules as atmo_place.py.  Number and kinds stay the same, so the cost does too.
Writes atmo_spots.json (what atmo_place.run() puts on the map: every spot with the house it needs, found by model and place, never by label)
and Saved/Paris/atmo/replan.md, the table old -> new.
A new smoke prefers a BACK_ wall (an instance, it cannot be destroyed).  Ruin smoke starts at most LOW above the ground, so it goes on from the rubble when its house
falls.  A higher one on a house that can be destroyed would hang in the air: it is bound to the house and stops when that falls."""
import json
import math
import os
import random
import re
import sys

import numpy as np

import atmo_place as p

TERRAIN = p.ROOT + "Saved/Paris/terrain/"
SPOTS = os.path.dirname(os.path.abspath(__file__)) + "/atmo_spots.json"
MESHES = json.load(open(p.SAVED + "meshes.json"))
MOUNTS = json.load(open(p.SAVED + "mounts.json"))
LOW = 250.0
NEW_FIRE = {"SouthCorner": ("C1", "F1", "F3C", "F3", "F2C", "F2B")}      # its own kinds of house are gone from that corner
WISH_BACK = 1500.0                                             # a wall that cannot be destroyed may be this much further away


def houses(folder):
    """Everything a fire or smoke can stand on, from the data the terrain team builds the map with."""
    data, out = json.load(open(TERRAIN + folder + "/Coop_Paris_dress.json")), []
    for e in data["ruins"]:
        if e["piece"].startswith("H_"):
            out.append(dict(mesh="SM_ParisHaus_" + e["piece"][2:], x=e["x"], y=e["y"], z=e["z"], yaw=e["yaw"], scale=1.0, back=e["kind"] == "back"))
    for e in data["actors"]:
        name = e["bp"].rsplit("/", 1)[1]
        if name.startswith("BP_ParisHeap_"):
            out.append(dict(mesh="SM_ParisHaus_Heap_" + name[13:], x=e["x"], y=e["y"], z=e["z"], yaw=e["yaw"], scale=e["scale"], back=False))
    return out


def ground(folder):
    layout = json.load(open(TERRAIN + folder + "/Coop_Paris_layout.json"))
    lay = layout["landscape"]
    h = (np.fromfile(TERRAIN + folder + "/Coop_Paris_height.raw", dtype="<u2").reshape(lay["verts_y"], lay["verts_x"]) - 32768.0) * 100.0 / 128.0
    return lambda x, y: float(h[int(round((y - lay["corner"][1]) / lay["quad_cm"])), int(round((x - lay["corner"][0]) / lay["quad_cm"]))])


TRIS = {}


def walls(r):
    if "tris" not in r:
        if r["mesh"] not in TRIS:
            TRIS[r["mesh"]] = np.concatenate([np.array(s["v"], float)[np.array(s["t"], int).reshape(-1, 3)] for s in MESHES[r["mesh"]] if s["t"]])
        t, c, s = TRIS[r["mesh"]] * r["scale"], math.cos(math.radians(r["yaw"])), math.sin(math.radians(r["yaw"]))
        r["tris"] = np.stack([r["x"] + t[..., 0] * c - t[..., 1] * s, r["y"] + t[..., 0] * s + t[..., 1] * c, r["z"] + t[..., 2]], axis=-1)
    return r["tris"]


def hits(around, start, way):
    """Distance (1 = whole way) to the first wall on the way, or None."""
    best, a, d = None, np.array(start, float), np.array(way, float)
    for r in around:
        t = walls(r)
        e1, e2 = t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]
        q = np.cross(d, e2)
        det = (e1 * q).sum(1)
        with np.errstate(divide="ignore", invalid="ignore"):
            s = a - t[:, 0]
            u = (s * q).sum(1) / det
            k = np.cross(s, e1)
            v, w = (k * d).sum(1) / det, (e2 * k).sum(1) / det
            ok = (abs(det) > 1e-9) & (u >= 0) & (v >= 0) & (u + v <= 1) & (w > 1e-4) & (w <= 1)
        if ok.any():
            best = min(best or 9.0, float(w[ok].min()))
    return best


def seen(all_houses, x, y, z):
    around = [r for r in all_houses if abs(r["x"] - x) < 1300 and -1300 < r["y"] - y < 4000]
    return hits(around, (x, y, z), (0.0, 2650.0, 4240.0)) is None


def under(all_houses, land, x, y, z):
    """How far below this point the next solid thing is (heap, floor or ground), cm."""
    around = [r for r in all_houses if math.hypot(r["x"] - x, r["y"] - y) < 1300]
    w = hits(around, (x, y, z + 120.0), (0.0, 0.0, -1000.0))
    to_ground = z - land(x, y)
    return min(to_ground, w * 1000.0 - 120.0) if w else to_ground


def pose(r):
    return dict(mesh=r["mesh"], back=r["back"], at=[round(r[k], 1) for k in "xyz"], yaw=round(r["yaw"], 1), scale=round(r["scale"], 3))


def main():
    old, new = houses(sys.argv[1]), houses(sys.argv[2])
    land = ground(sys.argv[2])
    before = json.load(open(SPOTS)) if os.path.exists(SPOTS) else {}
    if before.get("made_for") == sys.argv[1]:
        placed = dict(fires=[dict(f, at=f["host"]["at"]) for f in before["fires"]], smoke=[dict(s, x=s["at"][0], y=s["at"][1], z=s["at"][2]) for s in before["smoke"]])
    else:
        placed = json.load(open(p.SAVED + "placed_round6b.json"))
    layout = json.load(open(p.LAYOUT, encoding="utf-8"))
    circles, roads = p.keep_clear(layout), [(q["points"], q["width"] / 2) for q in layout["paths"]]
    busy = [tuple(a["at"]) for a in json.load(open(p.SAVED + "map.json")) if a["label"].startswith(p.LIVING)]
    busy += [tuple(a["at"]) for a in json.load(open(p.ROOT + "Saved/Paris/living2/placed2.json"))["placed"]]
    lines, spots, lost, notes = [], dict(made_for=sys.argv[2], fires=[], smoke=[]), [], []

    def host_of(thing, x, y):
        """The house of a placed thing, in the old and in the new data."""
        label = thing.get("by") or thing["host"]
        if isinstance(label, dict):
            x, y, label = *label["at"][:2], "Heaps" if "_Heap_" in label["mesh"] else label["mesh"].replace("SM_ParisHaus_", "CITY_H_") + "_0000"
        kind = "SM_ParisHaus_" + re.sub(r"^CITY_H_|_\d{4}$", "", label)
        fits = [r for r in old if (r["mesh"].startswith("SM_ParisHaus_Heap") if "Heaps" in label else r["mesh"] == kind)]
        a = min(fits, key=lambda r: math.hypot(r["x"] - x, r["y"] - y))
        same = [r for r in new if r["mesh"] == a["mesh"] and math.hypot(r["x"] - a["x"], r["y"] - a["y"]) < 400.0 and abs((r["yaw"] - a["yaw"] + 180) % 360 - 180) < 10.0]
        return a, min(same, key=lambda r: math.hypot(r["x"] - a["x"], r["y"] - a["y"])) if same else None

    def along(a, b, at):
        """A place that goes with its house from pose a to pose b."""
        t = math.radians(b["yaw"] - a["yaw"])
        dx, dy = at[0] - a["x"], at[1] - a["y"]
        return [b["x"] + dx * math.cos(t) - dy * math.sin(t), b["y"] + dx * math.sin(t) + dy * math.cos(t), at[2] + b["z"] - a["z"]]
    moved = 0
    for i, f in enumerate(placed["fires"]):
        a, b = host_of(f, *f["at"][:2])
        row = {k: f[k] for k in ("key", "size", "flames", "light", "column", "inside", "pitch")}
        if b:
            moved += math.dist([a[k] for k in "xyz"], [b[k] for k in "xyz"]) > 1.0
            row.update(host=pose(b), flames=[[*along(a, b, q[:3]), q[3]] for q in f["flames"]], light=along(a, b, f["light"]), column=along(a, b, f["column"]), inside=along(a, b, f["inside"]) if f["inside"] else None)
        spots["fires"].append(row)
        if not b:
            lost.append(("fire", i, a, f))
    for i, s in enumerate(placed["smoke"]):
        a, b = host_of(s, s["x"], s["y"])
        row = dict(name=s.get("name") or "Smoke_%s_%02d" % (s["kind"], i), kind=s["kind"], scale=s["scale"], at=[s["x"], s["y"], s["z"]], bound=False)
        if b:
            moved += math.dist([a[k] for k in "xyz"], [b[k] for k in "xyz"]) > 1.0
            row.update(host=pose(b), at=along(a, b, row["at"]))
        spots["smoke"].append(row)
        if not b:
            lost.append(("smoke", i, a, s))
    print("fires %d, smokes %d; went along with a moved house: %d; house gone: %d" % (len(spots["fires"]), len(spots["smoke"]), moved, len(lost)))
    taken = set()
    for what, i, a, f in lost:
        if what != "fire":
            continue
        for r in sorted(new, key=lambda r: math.hypot(r["x"] - a["x"], r["y"] - a["y"])):
            far = math.hypot(r["x"] - a["x"], r["y"] - a["y"])
            if far > 2600.0:
                raise SystemExit("fire %s: no fitting house within 26 m" % f["key"])
            if r["back"] or p.kind_of(r) not in NEW_FIRE[f["key"]]:
                continue
            rng = random.Random("%d%s" % (p.SEED, f["key"]))
            free = lambda w, r=r: any(math.dist(p.to_world(r, w["x"], w["y"], w["sill"] + w["h"] / 2), b) < 350.0 for b in busy)      # noqa: E731
            place = p.fire_places(f["size"], MOUNTS[r["mesh"]], rng, free, False)
            column = p.to_world(r, *place["column"])
            thing = p.in_the_way(column[0], column[1], column[2] - r["z"], p.SIZE[f["size"]]["column"], circles)
            flames = [[*p.to_world(r, *q[:3]), q[3]] for q in place["flames"]]
            show = sum(seen(new, q[0], q[1], q[2] + 60.0) for q in flames)
            if thing or show < len(flames) / 2:
                print("fire %s: not %s at %.0f %.0f (%s)" % (f["key"], r["mesh"], r["x"], r["y"], thing or "hidden"))
                continue
            spots["fires"][i].update(host=pose(r), flames=flames, light=list(p.to_world(r, *place["light"])), column=list(column), inside=None)
            taken.add(id(r))
            lines.append((f["key"] + " (fire, %s)" % f["size"], a, a["x"], a["y"], a["z"], r, r["x"], r["y"], r["z"], "%d of %d flames seen by the camera" % (show, len(flames))))
            break
    fits = {"Heavy": ("B1", "B2", "C1"), "Shell": ("B1", "B2", "B3", "C2", "F2B", "F3", "F3B", "F3C", "Y1"), "Wisp": ("F5", "F7", "F8", "P1", "P2", "Heap", "F3C", "F2B", "Y1")}
    order = {"Heavy": 0, "Shell": 1, "Wisp": 2}
    for what, i, a, s in sorted((q for q in lost if q[0] == "smoke"), key=lambda q: order[q[3]["kind"]]):
        kind, why = s["kind"], {}
        waiting = {q[1] for q in lost if q[0] == "smoke"} - {k for k, row in enumerate(spots["smoke"]) if "host" in row}
        others = [row for k, row in enumerate(spots["smoke"]) if k not in waiting]
        best = None
        for r in new:
            far = math.hypot(r["x"] - s["x"], r["y"] - s["y"])
            if far > 5000.0 or p.kind_of(r) not in fits[kind] or id(r) in taken:
                continue
            for t in (t for t in MOUNTS[r["mesh"]]["tops"] if t["z"] < 260 and t["m2"] >= 2.0):
                x, y, z = p.to_world(r, t["x"], t["y"], t["z"] * 0.8)
                no = None
                if abs(x) > 21900 or abs(y) > 35000:
                    no = "outside"
                elif any(math.hypot(x - b[0], y - b[1]) < 500.0 for b in busy):
                    no = "living things"
                elif any(math.hypot(x - o["at"][0], y - o["at"][1]) < (p.SMOKE_APART[kind] if o["kind"] == kind else 1300.0) for o in others):
                    no = "too near another smoke"
                elif any(math.hypot(x - f["column"][0], y - f["column"][1]) < 1700.0 for f in spots["fires"]):
                    no = "too near a fire"
                elif not -100.0 < under(new, land, x, y, z) < 60.0:
                    no = "in the air"
                elif not seen(new, x, y, z + p.PLUME[kind][1] * 0.45):
                    no = "hidden"
                else:
                    no = p.in_the_way(x, y, z - r["z"], kind, circles, roads if kind != "Wisp" else ())
                if no:
                    why[no] = why.get(no, 0) + 1
                    continue
                cost = far + (0.0 if r["back"] else WISH_BACK)
                if best is None or cost < best[0]:
                    best = (cost, r, (x, y, z), far)
        if best is None:
            notes.append("NO PLACE for %s %d at %.0f %.0f: %s" % (kind, i, s["x"], s["y"], why))
            continue
        _c, r, at, far = best
        taken.add(id(r))
        spots["smoke"][i].update(host=pose(r), at=list(at), bound=False)
        lines.append((spots["smoke"][i]["name"], a, s["x"], s["y"], s["z"], r, *at, "wall that stays" if r["back"] else "can be destroyed: smoke goes on from the rubble, %.0f cm over the ground" % (at[2] - land(*at[:2]))))
    # everything that stays, in the new surroundings
    for row in spots["smoke"]:
        if "host" not in row:
            continue
        x, y, z = row["at"]
        row["bound"] = z - land(x, y) > LOW and not row["host"]["back"]
        gap = under(new, land, x, y, z)
        if not -100.0 < gap < 60.0:
            notes.append("%s at %.0f %.0f: next solid thing is %.0f cm below" % (row["name"], x, y, gap))
        if not seen(new, x, y, z + p.PLUME[row["kind"]][1] * 0.45):
            notes.append("%s at %.0f %.0f: a wall stands before it%s" % (row["name"], x, y, "" if seen(old, x, y, z + p.PLUME[row["kind"]][1] * 0.45) else " (in the old map too)"))
    for f in spots["fires"]:
        n, was = [sum(seen(h, q[0], q[1], q[2] + 60.0) for q in f["flames"]) for h in (new, old)]
        if n < len(f["flames"]):
            notes.append("fire %s: %d of %d flames seen by the camera (old map %d)" % (f["key"], n, len(f["flames"]), was))
    short = lambda r: ("BACK " if r["back"] else "") + r["mesh"].replace("SM_ParisHaus_", "")      # noqa: E731
    table = ["| Effect | Old house, place (x, y, z) | New house, place (x, y, z) | Moved | Note |", "|---|---|---|---|---|"]
    for name, a, x, y, z, r, u, v, w, note in lines:
        table.append("| %s | %s (%.0f, %.0f, %.0f) | %s (%.0f, %.0f, %.0f) | %.0f m | %s |" % (name, short(a), x, y, z, short(r), u, v, w, math.hypot(u - x, v - y) / 100, note))
    open(p.SAVED + "replan.md", "w").write("\n".join(table + [""] + notes) + "\n")
    print("\n".join(table + notes))
    if any("host" not in q for q in spots["fires"] + spots["smoke"]):
        raise SystemExit("not complete, atmo_spots.json not written")
    json.dump(spots, open(SPOTS, "w"), indent=1)
    print("written", SPOTS)


if __name__ == "__main__":
    main()
