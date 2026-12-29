"""The places a match hangs on, asked one by one in the navmesh as it lies in the file: ramp feet, ramps, bridge heads, bridges, capture places, howitzer lanes; and a count of what stands in the map.

    vel_places_check.run(tag)      in an editor with the map open; writes V:/RR_Velbert/terrain/<tag>/places.txt. Changes nothing."""
import collections
import json
import math
import os
import sys

import unreal

import vel_common as pc
import vel_nav_check as nc

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/bridges")
import brg_plan as BRG  # noqa: E402

VEHICLES = ("LightTank", "MediumTank", "HeavyTank")
NEED = {"Character": 2, "LightTank": 2, "MediumTank": 2, "HeavyTank": 2}          # free width in metres of the navmesh itself; the mesh is already drawn in by the class's radius


def width(nav, i, s, reach=9):
    """Widest free piece (m) across piece i at station s, asked every metre."""
    best = run = 0
    for v in range(-reach, reach + 1):
        run = run + 1 if nc.on_mesh(nav, BRG.at(i, s, float(v)), 60.0) else 0
        best = max(best, run)
    return best


def share(nav, x, y, radius):
    got = [nc.on_mesh(nav, (x + dx * 100.0, y + dy * 100.0), 60.0) for dx in range(-radius, radius + 1) for dy in range(-radius, radius + 1) if dx * dx + dy * dy <= radius * radius]
    return 100.0 * sum(got) / len(got)


def run(tag):
    navs, filters = nc.navs_and_filters()
    lines, bad = [], []

    def say(text, ok=True):
        lines.append(("" if ok else "NOT OK  ") + text)
        if not ok:
            bad.append(text)
        print(lines[-1])

    hq = pc.feature("hq")["points"][0]
    for i in BRG.RAMPS + ("hb1", "hb2", "nb1", "nb2"):
        L = BRG.frame(i)[2]
        for k in VEHICLES + ("Character",):
            out = {}
            for name, stations in (("foot / west head", [-L / 2 - s for s in (12, 9, 6, 3, 0)]), ("way", [-L / 2 + t for t in range(2, int(L) - 1, 3)]), ("top / east head", [L / 2 + s for s in (0, 3, 6, 9, 12)])):
                w = [(width(navs[k], i, s), round(s, 1)) for s in stations]
                out[name] = min(w)
            length = nc._find(navs[k], filters[k], BRG.at(i, -L / 2 - 12.0), BRG.at(i, L / 2 + 12.0))
            ok = length is not None and length < 1.6 * (L + 24.0) and all(v[0] >= NEED[k] for v in out.values())
            say("%-4s%-11s narrowest (m free, at station) %s  straight %.0f m, driven %s" % (i, k, out, L + 24.0, "%.0f" % length if length else None), ok)
    for name, at in (("control bunker", (-7800.0, -5600.0)), ("observation post", (-20600.0, 29200.0))):
        ring = [(at[0] + 900.0 * math.cos(a * math.pi / 6), at[1] + 900.0 * math.sin(a * math.pi / 6)) for a in range(12)]
        for k in ("Character",) + VEHICLES:
            on = sum(nc.on_mesh(navs[k], p, 100.0) for p in ring)
            say("%-17s%-11s free places on the ring of 9 m: %d of 12, free within 12 m %.0f %%" % (name, k, on, share(navs[k], at[0], at[1], 12)), on >= (6 if k == "Character" else 0))
    with open("V:/RR_Velbert/guns/pads.json") as handle:
        places = json.load(handle)["places"]
    for place, data in sorted(places.items()):
        for pad in data["pads"]:
            x, y = pad["at"][:2]
            for k in ("LightTank", "MediumTank", "HeavyTank"):
                gaps = [d for d in range(0, 21) if not nc.on_mesh(navs[k], (x + 100.0 * d, y), 60.0)]
                start = min(2500.0, 29600.0 - x)                                  # place 3 lies 20 m from the play border
                length = nc._find(navs[k], filters[k], (x + start, y), (x, y))
                gaps = [d for d in gaps if d * 100.0 <= start]
                ok = not gaps and length is not None and length < start / 100.0 + 10.0
                say("%s pad %s %-11s lane from the north: metres off the mesh %s, driven %s m of %.0f, circle of 5 m free %.0f %%" % (place, pad["pad"], k, gaps, "%.0f" % length if length else None, start / 100.0, share(navs[k], x, y, 5)), ok)
    count, plants = collections.Counter(), collections.Counter()
    for a in pc.all_actors():
        label = a.get_actor_label()
        count["_".join(label.split("_")[:2]) if label.startswith(("VEL_", "FILL_")) else label.split("_")[0]] += 1
        if label.startswith("PLANT_"):
            c = a.get_component_by_class(unreal.HierarchicalInstancedStaticMeshComponent)
            n = c.get_instance_count() if c else 0
            mesh = c.get_editor_property("static_mesh") if c else None
            plants[label[6:].rsplit("_", 1)[0]] += n
            if not n or mesh is None:
                say("empty plant group %s" % label, False)
    with open(pc.GEN + "dress.json") as handle:
        want = collections.Counter(p[0] for p in json.load(handle)["plants"])
    for name in sorted(set(want) | set(plants)):
        if want[name] != plants[name] or not plants[name]:
            say("plants %s: %d in the map, %d in the list" % (name, plants[name], want[name]), False)
    say("plants in the map: %d in %d kinds; heather %s" % (sum(plants.values()), len(plants), {k: v for k, v in sorted(plants.items()) if k.startswith("Heath")}))
    say("actors: %s" % dict(count.most_common(40)))
    os.makedirs(pc.WORK + tag, exist_ok=True)
    with open(pc.WORK + tag + "/places.txt", "w") as handle:
        handle.write("\n".join(lines) + "\n\nnot ok: %d\n" % len(bad))
    print("PLACES not ok: %d of %d lines" % (len(bad), len(lines)))
    return bad
