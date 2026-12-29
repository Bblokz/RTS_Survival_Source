"""Before a round is saved: the number of actors of each package against its placement.json, the navigation check, and every route against the round before. Raises, so that nothing is saved.
    VELBERT_BEFORE=<tag of the round before> switches it on (req/nav_save.py)."""
import json
import os

import vel_common as pc
import vel_placement_import as imp

ROUTE_M = float(os.environ.get("VELBERT_ROUTE_M", 5.0))          # a route may be this much longer or shorter than in the round before


def check(tag, before, bad):
    faults, labels = [], [a.get_actor_label() for a in pc.all_actors()]
    for package in imp.packages():
        data = imp._json(package)
        if not data or not imp.delivered(package):
            continue
        want = sum(1 for e in data.get("actors", []) if not (package == "heath" and e["label"].endswith(imp.LEFT_OUT)))
        have = sum(1 for l in labels if l.startswith(data["prefix"]))
        pc.log("gate %s: %d actors, wanted %d" % (package, have, want))
        if have != want:
            faults.append("%s has %d actors, wanted %d" % (package, have, want))
    if bad:
        faults.append("%s routes or places not as wanted" % bad)
    now, old = (json.load(open(pc.WORK + t + "/nav.json")) for t in (tag, before))
    length = lambda text: float(text.split("/")[0]) if text and text.split("/")[0].strip().replace(".", "").isdigit() else text
    rows = {r["route"]: r for r in now["routes"]}
    worst, moved = 0.0, tuple(q for q in os.environ.get("VELBERT_MOVED", "").split(",") if q)      # goals that this round puts elsewhere on purpose: told, not refused
    for r in old["routes"]:
        n = rows.get(r["route"])
        if n is None:
            faults.append("route %s is missing" % r["route"])
            continue
        for unit in ("Character", "LightTank", "MediumTank", "HeavyTank"):
            a, b = length(r.get(unit)), length(n.get(unit))
            if r["route"].split()[-1] in moved:
                pc.log("gate moved goal, route %s %s: %s, before %s" % (r["route"], unit, b, a))
                if not isinstance(b, float):
                    faults.append("route %s %s: %s" % (r["route"], unit, b))
                continue
            if isinstance(a, float) and isinstance(b, float):
                worst = max(worst, abs(a - b))
                if abs(a - b) > ROUTE_M:
                    faults.append("route %s %s: %.0f m, before %.0f m" % (r["route"], unit, b, a))
            elif a != b:
                faults.append("route %s %s: %s, before %s" % (r["route"], unit, b, a))
    pc.log("gate routes: %d compared, largest change %.0f m; actors in the map %d" % (len(old["routes"]), worst, len(labels)))
    if faults:
        raise RuntimeError("ROUND GATE, map NOT saved: " + " | ".join(faults))
    pc.log("ROUND GATE passed")
