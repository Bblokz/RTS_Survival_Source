"""python make_cap_list.py <out list> <texture id> [...]: capture list of every combat user of those textures, at rank 2."""
import json, sys
ROOT = "C:/Users/basbl/AppData/Local/Temp/claude/s/477664656651/scratchpad/vetcamo/"
wt = json.load(open(ROOT + "work_table.json")); src = json.load(open(ROOT + "sources.json"))
combat = set(json.load(open(ROOT + "vehicle_scope.json"))["combat"])
ids = set(sys.argv[2:]); seen = set(); lines = []
classes = {}
for l in open(ROOT + "vehicle_classes.txt"):
    l = l.strip()
    if l:
        classes[l.split(".")[0].split("/")[-1]] = l
for tex, e in wt.items():
    if src[tex]["id"] not in ids:
        continue
    for u in e["users"]:
        pkg = u.split(".")[0]; name = pkg.split("/")[-1]
        if name in seen or name not in combat or name.endswith("_Thumbnail"):
            continue
        seen.add(name)
        lines.append("%s=%s|Veterancy=2" % (name, classes[name]))
open(sys.argv[1], "w").write("\n".join(sorted(lines)) + "\n")
print(len(lines), "vehicles")
