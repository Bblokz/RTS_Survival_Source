"""Approximate the skirmish AI refinery site search round a node (SearchAroundAnchor + IsSiteClear + CoversHarvestField)
against the dress JSON: blockers (boxes), other actors (footprint circles), rocks (circles). argv: node_x node_y [label-prefix-to-ignore]"""
import json, math, sys
T = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Leitungsbruch/terrain/"
d = json.load(open(T + "LB_dress.json")); F = json.load(open(T + "lb_footprints.json"))
nx, ny = float(sys.argv[1]), float(sys.argv[2]); ign = sys.argv[3] if len(sys.argv) > 3 else None
STATIC = True
HX, HY = 1100 + 260, 1250 + 260
MEAS = {k.rsplit("/", 1)[1]: max(v["ext"][0], v["ext"][1]) for k, v in F["bp"].items()}
obs = []
for a in d["actors"]:
    if ign and a["label"].startswith(ign): continue
    if a.get("blocker"):
        obs.append(("box", a["x"], a["y"], a["scale"][0] * 50, a["scale"][1] * 50, a["label"])); continue
    if STATIC: continue    # IsSiteClear ignores ECC_Destructible: only blockers and rocks count
    nm = a["bp"].rsplit("/", 1)[1].split(".")[0]
    r = 220.0 if "Fence" in nm else 0.8 * MEAS.get(nm, 300.0)
    if nm.startswith("SM_") or nm.startswith("Atlassed"): r = 300.0       # plant meshes: their blocker carries them
    obs.append(("c", a["x"], a["y"], r, 0, a["label"]))
for r_ in d["ism"]:
    k = r_["mesh"].rsplit("SM_DesertRock_", 1)[-1]
    e = F["rock"].get(k, {"ext": [300, 300, 0]})["ext"]; obs.append(("c", r_["x"], r_["y"], 0.8 * max(e[0], e[1]) * r_["scale"], 0, "rock"))
def hit(sx, sy):
    for o in obs:
        if o[0] == "box":
            if abs(o[1] - sx) < HX + o[3] and abs(o[2] - sy) < HY + o[4]: return o[5]
        else:
            dx = max(abs(o[1] - sx) - HX, 0); dy = max(abs(o[2] - sy) - HY, 0)
            if math.hypot(dx, dy) < o[3]: return o[5]
    return None
first = None
for rad in (1800, 2950, 4100):
    row = []
    for i in range(12):
        a = math.radians(30 * i); sx, sy = nx + math.cos(a) * rad, ny + math.sin(a) * rad
        if abs(sx - nx) < 1100 + 450 and abs(sy - ny) < 1250 + 450: row.append("%3d:node" % (30 * i)); continue
        h = hit(sx, sy)
        row.append("%3d:%s" % (30 * i, "OK" if h is None else h[:14]))
        if h is None and first is None: first = (rad, 30 * i, round(sx), round(sy))
    print(rad, " ".join(row))
print("first clear site:", first)
if first:
    _, _, fx, fy = first
    inside = [a["label"] for a in d["actors"] if abs(a["x"] - fx) < HX + 300 and abs(a["y"] - fy) < HY + 300]
    print("dress actors in (or within 3 m of) its box (the AI builds over destructibles):", inside)
