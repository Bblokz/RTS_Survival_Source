"""Compares test_*.tsv (run_chevron_test.sh) with placements.json."""
import json, sys
W = "D:/UE5Projects/RTS_Survival/Saved/SovietVehicleTeamColor/"
P = json.load(open(W + "placements.json")); bad = []
K = ["HullFrontTipX", "HullRearTipX", "CentreY", "HullArm", "HullMinZ", "TurretTipX", "TurretArm", "TurretTopZ", "BoxMinX", "BoxMaxX", "BoxMinZ", "BoxHalfWidth"]
for name, alpha in (("color", 1), ("none", 0), ("enemy", 0)):
    try:
        rows = [l.rstrip("\n").split("\t") for l in open(W + "test_%s.tsv" % name)]
    except OSError:
        bad.append(name + ": no result file"); continue
    bad += ["%s: %s" % (name, r) for r in rows if len(r) != 9]
    rows = [r for r in rows if len(r) == 9]; seen, units = set(), {}
    for r in rows:
        color, place = [float(x) for x in r[7].split(",")], [float(x) for x in r[8].split(",")]; p = P.get(r[3]); who = r[0].split(".")[-1] + " " + r[2]
        if p is None:
            if any(place): bad.append("%s: %s has a place without an entry" % (name, who))
            continue
        seen.add(r[3]); units[r[0]] = 1
        if color[3] != alpha: bad.append("%s: %s alpha %s" % (name, who, color[3]))
        want = [p.get(k, 0) for k in K] if alpha else [0] * 12
        if alpha and want[11] <= 0: want[11] = 1  # C++ always writes the last float, it marks a placed mesh
        if any(abs(a - b) > .02 for a, b in zip(place, want)): bad.append("%s: %s place %s, expected %s" % (name, who, place, want))
    vehicles = {r[0] for r in rows if "HQ_Truck" not in r[0]}
    bad += ["%s: no chevron on %s" % (name, v) for v in sorted(vehicles - set(units))]
    if set(P) - seen: bad.append("%s: never seen %s" % (name, sorted(m.split(".")[-1] for m in set(P) - seen)))
    print("%s: %d vehicles, %d meshes with a place" % (name, len(vehicles), len(seen)))
print("\n".join(sorted(set(bad))[:60])); print("PASS" if not bad else "FAIL %d" % len(set(bad))); sys.exit(bool(bad))
