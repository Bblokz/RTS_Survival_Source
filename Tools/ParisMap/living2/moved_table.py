"""moved_table.py <old placed2.json> <new placed2.json>: which pieces have another place, by kind and wish."""
import json, math, sys
old, new = ([p for p in json.load(open(f))["placed"]] for f in sys.argv[1:3]); kept = 0; rows = []
for kind in sorted({p["kind"] for p in old + new}):
    A, B = [p for p in old if p["kind"] == kind], [p for p in new if p["kind"] == kind]
    pairs = sorted((0 if a["why"] == b["why"] else 1, math.dist(a["at"], b["at"]), i, j) for i, a in enumerate(A) for j, b in enumerate(B)); ua, ub = set(), set()
    for _, d, i, j in pairs:
        if i in ua or j in ub: continue
        ua.add(i); ub.add(j)
        if d < 5 and abs((A[i]["yaw"] - B[j]["yaw"] + 180) % 360 - 180) < 1: kept += 1
        else: rows.append((kind, A[i]["why"], A[i]["at"], B[j]["at"], "%.1f m" % (d / 100)))
    rows += [(kind, a["why"], a["at"], "NO PLACE", "") for i, a in enumerate(A) if i not in ua] + [(kind, b["why"], "new", b["at"], "") for j, b in enumerate(B) if j not in ub]
print("old", len(old), "new", len(new), "same place", kept, "other", len(rows))
for r in rows: print("| %s | %s | %s | %s | %s |" % r)
