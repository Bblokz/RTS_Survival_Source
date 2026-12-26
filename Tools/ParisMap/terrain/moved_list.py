"""moved_list.py <old gen folder> <new gen folder>   what stands elsewhere or is gone, for the teams whose fires, smoke and sounds hang on it.
Compares the two data sets directly, so it holds every cause (courts, back streets, heaps, base grounds, cover).  Writes <new>/moved.json."""
import json, math, os, sys

W = "D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/"


def things(folder):
    data = json.load(open(W + folder + "/Coop_Paris_dress.json"))
    return [(e.get("piece") or e["bp"].rsplit("/", 1)[1], e["x"], e["y"], round(e.get("yaw", 0.0)), "ruin" if "piece" in e else e["kind"]) for key in ("ruins", "actors") for e in data[key]]


old, new = things(sys.argv[1]), things(sys.argv[2])
same = {(a[0], round(a[1]), round(a[2])) for a in old} & {(a[0], round(a[1]), round(a[2])) for a in new}
gone = [a for a in old if (a[0], round(a[1]), round(a[2])) not in same]
come = [a for a in new if (a[0], round(a[1]), round(a[2])) not in same]
pairs = sorted((math.hypot(a[1] - b[1], a[2] - b[2]), i, j) for i, a in enumerate(gone) for j, b in enumerate(come) if a[0] == b[0] and math.hypot(a[1] - b[1], a[2] - b[2]) < 1200.0)
used_i, used_j, out = set(), set(), []
for d, i, j in pairs:
    if i not in used_i and j not in used_j:
        used_i.add(i); used_j.add(j)
        out.append({"what": gone[i][0], "kind": gone[i][4], "old": [gone[i][1], gone[i][2]], "new": [come[j][1], come[j][2]], "metres": round(d / 100.0, 1)})
out += [{"what": a[0], "kind": a[4], "old": [a[1], a[2]], "new": None} for i, a in enumerate(gone) if i not in used_i]
json.dump(out, open(W + sys.argv[2] + "/moved.json", "w"), indent=1)
moved = [e for e in out if e["new"]]
print("%d moved (at most %.1f m), %d gone, %d new" % (len(moved), max([e["metres"] for e in moved] + [0]), len(out) - len(moved), len(come) - len(used_j)))
kinds = {}
for e in out:
    k = kinds.setdefault(e["kind"], [0, 0]); k[0 if e["new"] else 1] += 1
print("by kind [moved, gone]:", kinds)


# houses.json: the same for the houses only, with labels and turns, for the place scripts of the other teams
def houses(folder):
    """A back wall has no actor of its own: it is instance n of a shared BACK_ actor (paris_dress_place.step_backs)."""
    out, seen = [], {}
    for i, e in enumerate(json.load(open(W + folder + "/Coop_Paris_dress.json"))["ruins"]):
        label = "CITY_%s_%04d" % (e["piece"], i)
        if e["kind"] == "back":
            n = seen.get(e["piece"], 0); seen[e["piece"]] = n + 1
            label = "BACK_%s_%d[%d]" % (e["piece"][2:], n % 3, n // 3)
        out.append({"label": label, "piece": e["piece"], "x": e["x"], "y": e["y"], "z": e["z"], "yaw": e["yaw"]})
    return out


def spot(h):
    return {"label": h["label"], "at": [h["x"], h["y"], h["z"]], "yaw": h["yaw"]}


was, now = houses(sys.argv[1]), houses(sys.argv[2])
pairs = sorted((math.hypot(a["x"] - b["x"], a["y"] - b["y"]), i, j) for i, a in enumerate(was) for j, b in enumerate(now) if a["piece"] == b["piece"] and math.hypot(a["x"] - b["x"], a["y"] - b["y"]) < 1200.0)
to, taken = {}, set()
for d, i, j in pairs:
    if i not in to and j not in taken:
        to[i] = (j, d); taken.add(j)
res = {"note": "old = %s, new = %s. " % (sys.argv[1], sys.argv[2]) + "cm, degrees. Every label number may change: match by position. BACK_x_k[n] = instance n of the instanced actor BACK_x_k (solid, cannot be destroyed); CITY_ = its own actor, can be destroyed and then sinks.", "moved": [], "turned_only": [], "removed": [], "relabelled": [], "new_houses": [spot(h) for j, h in enumerate(now) if j not in taken]}
for i, a in enumerate(was):
    if i not in to:
        near = sorted((math.hypot(a["x"] - b["x"], a["y"] - b["y"]), j) for j, b in enumerate(now))
        res["removed"].append({"old": spot(a), "left_within_40m": [dict(spot(now[j]), metres=round(d / 100.0, 1)) for d, j in near if d <= 4000.0]})
        continue
    b, d = now[to[i][0]], to[i][1]
    turn = abs((a["yaw"] - b["yaw"] + 180.0) % 360.0 - 180.0)
    if d > 1.0 or abs(a["z"] - b["z"]) > 1.0:
        res["moved"].append({"old": spot(a), "new": spot(b), "metres": round(d / 100.0, 2)})
    elif turn > 0.5:
        res["turned_only"].append({"old": spot(a), "new": spot(b)})
    elif a["label"] != b["label"]:
        res["relabelled"].append({"old": a["label"], "new": spot(b)})
json.dump(res, open(W + sys.argv[2] + "/houses.json", "w"), indent=1)
print("houses:", len(was), "->", len(now), {k: len(v) for k, v in res.items() if isinstance(v, list)}, "removed without a house within 40 m:", sum(1 for r in res["removed"] if not r["left_within_40m"]))
