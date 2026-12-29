"""Round 8, second plan: python plan_r8.py [how many, 40] -> V:/RR_Velbert/living/r8/plan.json = living/plan.json (nothing moved or renamed) + quiet things; r8/added.json, r8/living/test/plan_*.jpg.

Views in which nothing of mine moves come first, those without drifting leaves or fluff before the others; then views with one. Goes into use only if the frame cost allows (main decides)."""
import json
import math
import os
import random
import sys

import plan_r7 as R
import quiet_r7

P, OUT = R.P, "V:/RR_Velbert/living/r8/"


def count(plan, drift, arm=0):
    seen = plan.views[arm].seen
    n, one, two = len(seen), sum(len(s) > 0 for s in seen.values()), sum(len(s) > 1 for s in seen.values())
    with_drift = [len(s) + (len(drift[k]) if arm == 0 else 0) for k, s in seen.items()]
    out = dict(empty=n - one, one=round(100 * one / n, 1), two=round(100 * two / n, 1))
    if arm == 0:
        out.update(empty_with_drift=sum(c == 0 for c in with_drift), one_with_drift=round(100 * sum(c > 0 for c in with_drift) / n, 1), two_with_drift=round(100 * sum(c > 1 for c in with_drift) / n, 1))
    return out


HOSTS = {"TarpCorner": quiet_r7.STONES + ("Gravel", "CraterRim"), "PostRag": quiet_r7.POSTS + ("Tree_", "Veg_Thorn", "Veg_Bramble", "GUN_WireSpan")}      # caught in a thorn, under a stone


def beside(plan):
    """Every free place (raster of 2 m) in an empty view with a fitting host at most 5 m away: the rims of the ravines are too narrow for the random search."""
    view, stands, out, done = plan.views[0], [], [], set()
    for path in ("heath/placement.json", "village/placement.json", "guns/placement.json"):
        for a in P.read(path, {"actors": []})["actors"]:
            stands.append((a["at"][0], a["at"][1], a["class"].split("/")[-1].split(".")[0].replace("BP_VEL_", "")))
    for k in (k for k, s in view.seen.items() if not s):
        near = [h for h in stands if abs(h[0] - k[0]) < 4500 and abs(h[1] - k[1]) < 4500]
        for x in range(k[0] - 2000, k[0] + 3001, 200):
            for y in range(k[1] - 2800, k[1] + 2801, 200):
                if (x, y) in done or not view.depth(k, (x, y, P.ground(x, y) + 100)):
                    continue
                done.add((x, y))
                for kind, names in HOSTS.items():
                    host = min(((math.hypot(h[0] - x, h[1] - y), h[2]) for h in near if h[2].startswith(names)), default=(9e9, ""))
                    if host[0] <= 500 and plan.why_not(kind, x, y, margin=15) is None:
                        out.append((kind, x, y, 0, 30, host[1]))
    return out


def main():
    more = int(sys.argv[1]) if len(sys.argv) > 1 else 40
    old = json.load(open("V:/RR_Velbert/living/plan.json"))
    P.INFO.update(json.load(open("V:/RR_Velbert/living/fbx/info.json")))
    P.fill_grids()
    R.fill_stands()
    plan = P.Plan()
    drift = {k: set() for k in plan.views[0].at}
    for i in old["items"]:
        plan.items.append(i)
        name, (x, y, z), number = i["kind"], i["at"], i["label"].rsplit("_", 1)[1]
        plan.count[name] = max(plan.count.get(name, 0), int(number) if number.isdigit() else 0)
        if name not in P.DUST and name != "Train":
            plan.own.add(x, y, plan.radius(name), i["label"])
        for a, b in [(x, y)] if name != "Train" else [(x + p[0], y + p[1]) for p in i["ring"][::6]]:
            q = (a, b, (P.ground(a, b) if z is None else z) + 100)
            for v in plan.views:
                for k in v.shows(name, q):
                    if i["label"] not in v.seen[k]:
                        v.seen[k].append(i["label"])
            if name in ("DriftLeaves", "DriftFluff"):
                for k in plan.views[0].near(q):
                    if plan.views[0].depth(k, q):
                        drift[k].add(name)
    before = [count(plan, drift, a) for a in (0, 1)]
    seen = plan.views[0].seen

    def value(k):
        return {0: 6.0 if drift[k] else 10.0, 1: 1.0}.get(len(seen[k]), 0.0)
    first_view = lambda x, y: -21500 < x < -17700 and abs(y + 31200) < 4400                             # noqa: E731
    added = quiet_r7.add(P, plan, random.Random(88), R.wet, R.deep, first_view, R.STANDS, len(old["items"]) + more, value, beside(plan))
    names = [i["label"] for i in plan.items]
    if len(set(names)) != len(names) or plan.items[:len(old["items"])] != old["items"]:
        raise SystemExit("two things with one name, or an old thing was changed")
    new = plan.items[len(old["items"]):]
    os.makedirs(OUT + "living/test", exist_ok=True)
    json.dump(dict(items=plan.items, left_out=old["left_out"], coverage=P.report(plan)), open(OUT + "plan.json", "w"), indent=1)
    json.dump(new, open(OUT + "added.json", "w"), indent=1)
    keep, P.DROP = P.DROP, OUT
    P.picture(plan)
    P.DROP = keep
    print(len(new), "new:", {k: len(v) for k, v in added.items()}, "| in all", len(plan.items))
    for arm, was in enumerate(before):
        print("%d m before" % (P.ARMS[arm] / 100), was, "\n     after ", count(plan, drift, arm))
    print("still empty at 30 m:", sorted(k for k in seen if not seen[k])[:80])
    print("in water or ravine:", [i["label"] for i in new if R.deep(*i["at"][:2], 4) or (i["kind"] != "Reeds" and R.wet(*i["at"][:2], 2.0))])


if __name__ == "__main__":
    main()
