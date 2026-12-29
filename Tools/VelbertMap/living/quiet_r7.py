"""Round 7, quiet things: where the views of the usual zoom show fewer than two moving things after the foil is gone. Called by plan_r7.py.
Existing kinds and three small new ones (TarpCorner, PostRag, Reeds), always beside something that stands there; dark or earth-coloured; no kind twice in a usual view; none on lanes."""
import math

STONES = ("Boulder", "Block", "Talus", "Bank", "Fall_", "Tree_Fallen", "Tree_Logs", "Tree_Root", "LogPile", "Handcart", "HayRack", "CartShed", "LorryLoad", "BurntLorry", "HayWaggon")
POSTS = ("Fence", "Tree_Fence", "DryWall", "StoneWall", "FieldWall", "Tree_Snag", "Tree_Stump", "Apple", "Tree_Survivor", "Milestone", "Signpost", "GUN_Sign", "GUN_WirePole")
MOST_IN_ALL = 549


def add(P, plan, rng, wet, deep, first_view, stands, most=MOST_IN_ALL, value=None, extra=()):
    """value(view): what one more moving thing in this view is worth (round 8); without it the weights of round 7. extra: more candidates (kind, x, y, least, reach, host)."""
    kinds, usual = ("TarpCorner", "PostRag", "Reeds", "DeadLamp", "TelegraphPole", "BirdScarer", "FieldGate"), plan.views[0]
    spots = list(extra)
    for path in ("heath/placement.json", "village/placement.json", "guns/placement.json"):
        for a in P.read(path, {"actors": []})["actors"]:
            name = a["class"].split("/")[-1].split(".")[0].replace("BP_VEL_", "")
            for kind, hosts in (("TarpCorner", STONES), ("PostRag", POSTS)):
                if name.startswith(hosts):
                    spots.append((kind, a["at"][0], a["at"][1], 90, 420, name))
    for path in P.LAYOUT["paths"]:                                                                 # beside the roads: a lamp nobody lights any more, a pole with torn wire
        if path["id"] in ("north_road", "high_road") or path["kind"] == "road":
            for (x0, y0), (x1, y1) in zip(path["points"][:-1], path["points"][1:]):
                run = math.hypot(x1 - x0, y1 - y0)
                for m in range(int(run // 900)):
                    t = m * 900 / run
                    for side in (-1, 1):
                        off = side * (path["width"] / 2 + 260)
                        at = x0 + (x1 - x0) * t - (y1 - y0) / run * off, y0 + (y1 - y0) * t + (x1 - x0) / run * off
                        spots += [("DeadLamp", *at, 0, 300, "road"), ("TelegraphPole", *at, 60, 420, "road")]
    for i in range(-28500, 28501, 150):                                                             # the edge of the water: dry at the foot, wet within 1.2 m
        for j in range(-36500, 36501, 150):
            if wet(i, j, 1.6) and not wet(i, j, .5):
                spots.append(("Reeds", i, j, 0, 40, "water"))
    for i in range(-28000, 28001, 700):
        for j in range(-36000, 36001, 700):
            spots += [(k, i, j, 0, 300, "field") for k in ("BirdScarer", "FieldGate") if P.suits(k, i, j)]

    def free(name, x, y):
        why = plan.why_not(name, x, y, margin=15)
        return not (why or stands.hit(x, y, plan.radius(name)) or first_view(x, y) or deep(x, y, 4) or math.hypot(x + 26000, y - 33000) < 6000 or (name != "Reeds" and wet(x, y, 2.0)))

    taken = {}                                                                                      # kind -> views that have one
    for i in plan.items:
        if i["kind"] in kinds:
            taken.setdefault(i["kind"], set()).update(usual.shows(i["kind"], (i["at"][0], i["at"][1], P.ground(*i["at"][:2]) + 100)))
    places = []
    for kind, x, y, least, reach, host in spots:
        shown = set(usual.shows(kind, (x, y, P.ground(x, y) + 100)))
        if shown:
            places.append([None, kind, x, y, least, reach, host, shown])

    def worth(p):
        """A little less for the kind that is there often already."""
        if value:
            return sum(value(k) for k in p[7]) * 0.93 ** (plan.count.get(p[1], 0) / 8)
        return sum({0: 1.7, 1: 1.0}.get(len(usual.seen[k]), 0) for k in p[7]) * (0.86 ** (plan.count.get(p[1], 0) / 8) if p[1] not in ("Reeds",) else 1.25)
    added = {}
    while places and len(plan.items) < most:
        places = [p for p in places if not (p[7] & taken.get(p[1], set()))]
        for p in places:
            p[0] = worth(p)
        places.sort(key=lambda p: -p[0])
        if not places or places[0][0] < (0.6 if value else 1.5):
            break
        done = False
        for p in places[:400]:
            _w, kind, x, y, least, reach, host, _s = p
            for n in range(24):
                a, d = rng.uniform(0, 6.28), least + (reach - least) * (n + .5) / 24
                q = x + d * math.cos(a), y + d * math.sin(a)
                if free(kind, *q):
                    item = plan.put(kind, q[0], q[1], None, rng.uniform(-22, 22), beside_what=host)
                    taken.setdefault(kind, set()).update(usual.shows(kind, (q[0], q[1], P.ground(*q) + 100)))
                    added.setdefault(kind, []).append(item)
                    done = True
                    break
            places.remove(p)
            if done:
                break
        if not done:
            continue
    return added
