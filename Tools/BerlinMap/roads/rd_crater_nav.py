"""Per crater: HeavyTank / Character path across the road past the crater (two points 1.4 R + 4 m either side along
the lane) and a Character path into the bowl. Prints only problems. Editor, navmesh built."""
import json
import math
import sys

import unreal as u

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap")
import berlin_nav_probe as bnp  # noqa: E402
import berlin_map_build as bmb  # noqa: E402

PLAN = "D:/UE5Projects/RTS_Survival/Saved/Berlin/roads/plan_%s/plan.json" % globals().get("TAG", "Ger")
bmb.load_layout()
bnp.W = bmb.world()
N = bnp.navs()
F = {ag: u.EditorAssetLibrary.load_blueprint_class(bnp.F + fl) for ag, fl in bnp.AGENTS}
plan = json.load(open(PLAN))
lines = {r["lid"]: r["line"] for r in plan["roads"]}
bad = 0
for cr in plan["craters"]:
    line = lines[cr["road"]]
    k = min(range(len(line)), key=lambda q: math.hypot(line[q][0] - cr["x"], line[q][1] - cr["y"]))
    a, b = line[max(0, k - 1)], line[min(len(line) - 1, k + 1)]
    tx, ty = b[0] - a[0], b[1] - a[1]
    ln = math.hypot(tx, ty) or 1.0
    tx, ty = tx / ln, ty / ln
    off = cr["R"] * 140.0 + 400.0
    p0 = (cr["x"] - tx * off, cr["y"] - ty * off)
    p1 = (cr["x"] + tx * off, cr["y"] + ty * off)
    row = {}
    for ag in ("Character", "HeavyTank"):
        row[ag] = bnp.query(N[ag], F[ag], p0, p1)
    row["into"] = bnp.query(N["Character"], F["Character"], p0, (cr["x"], cr["y"]))
    straight = 2 * off / 100.0
    worse = any(v is None for v in row.values()) or (row["HeavyTank"] or 0) > straight * 1.6 + 6
    if worse:
        bad += 1
        print("CRATER", cr["name"], "R", round(cr["R"], 1), row, "straight", round(straight))
print("crater nav problems", bad, "of", len(plan["craters"]))
