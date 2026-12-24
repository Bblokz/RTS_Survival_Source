"""Compares state_before_data.json and state_after_data.json (ue_material_state.py): only the chevron node may be new."""
import json, sys
W = "D:/UE5Projects/RTS_Survival/Saved/SovietVehicleTeamColor/"
# The parameters the chevron function brings along, with its own defaults; everything else must be equal.
NEW = {"vector TeamColor": [0.0] * 4, "vector TC_ChevronHull": [0.0] * 4, "vector TC_ChevronTurret": [0.0] * 4, "vector TC_ChevronBox": [0.0] * 4, "scalar TC_ChevronTint": 0.63, "scalar TC_ChevronShade": 0.45}
a, b = (json.load(open(W + "state_%s_data.json" % x)) for x in ("before", "after")); bad = []
for part in ("base", "inst"):
    for p, y in b[part].items():
        old = a[part].get(p, {"params": {}})["params"]; got = {k: y["params"].pop(k, None) for k in NEW if k not in old}
        if got != NEW: bad.append("chevron parameters of %s: %s" % (p.split("/")[-1], got))
for p, x in a["base"].items():
    y = b["base"].get(p)
    if not y: bad.append("gone " + p); continue
    n = p.split(".")[-1]
    if y["chevrons"] != 1 or not y["reaches"]: bad.append("%s: %s chevrons, reaches Base Color %s" % (n, y["chevrons"], y["reaches"]))
    if len(y.get("texture_in", [])) != 1: bad.append("%s: inputs %s" % (n, y.get("texture_in")))
    if y["nodes"] != x["nodes"] + 1: bad.append("%s: nodes %d -> %d" % (n, x["nodes"], y["nodes"]))
    for k in x:
        if k not in ("nodes", "chevrons", "reaches", "base_color", "texture_in") and x[k] != y.get(k):
            d = {q: (x[k].get(q), y[k].get(q)) for q in set(x[k]) | set(y[k]) if x[k].get(q) != y[k].get(q)} if isinstance(x[k], dict) else (x[k], y.get(k)); bad.append("%s %s: %s" % (n, k, d))
if set(a["inst"]) != set(b["inst"]): bad.append("instances %s" % (set(a["inst"]) ^ set(b["inst"])))
for p, x in a["inst"].items():
    y = b["inst"].get(p)
    if y and x != y: bad.append("instance %s: %s" % (p.split("/")[-1], {q: (x["params"].get(q), y["params"].get(q)) for q in set(x["params"]) | set(y["params"]) if x["params"].get(q) != y["params"].get(q)}))
print("%d materials, %d instances compared" % (len(a["base"]), len(a["inst"]))); print("\n".join(bad[:40])); print("PASS" if not bad else "FAIL %d" % len(bad)); sys.exit(bool(bad))
