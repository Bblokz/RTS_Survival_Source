"""Per-vehicle gap check: every camo slot of every combat vehicle (runtime_inventory.tsv) must have a veterancy swap,
i.e. its texture's out/<id>/spec.json exists and was applied (applied.json). Also counts marked slots per vehicle.
    python gap_check.py   -> gap_report.txt"""
import json, os, collections

ROOT = "C:/Users/basbl/AppData/Local/Temp/claude/s/477664656651/scratchpad/vetcamo/"
wt = json.load(open(ROOT + "work_table.json"))
src = json.load(open(ROOT + "sources.json"))
scope = json.load(open(ROOT + "vehicle_scope.json"))
applied = set(json.load(open(ROOT + "applied.json"))) if os.path.exists(ROOT + "applied.json") else set()
norm = lambda p: p.split(".")[0]

material_texture = {}
for tex, e in wt.items():
    for m in e["materials"]:
        material_texture[norm(m)] = src[tex]["id"]
marked_meshes = collections.defaultdict(set)
for tid in applied:
    spec = json.load(open(ROOT + "out/" + tid + "/spec.json"))
    for mark in spec.get("marked", []):
        for mesh in mark["meshes"]:
            marked_meshes[tid].add(norm(mesh))

combat = set(scope["combat"])
rows = collections.defaultdict(list)
for line in open(ROOT + "runtime_inventory.tsv", encoding="utf-8"):
    f = line.rstrip("\n").split("\t")
    if len(f) < 7:
        continue
    vehicle, actor, comp, mesh, slot, material, kind = f[:7]
    rows[norm(vehicle).split("/")[-1]].append((norm(mesh), slot, norm(material)))

lines, missing_total, ok = [], 0, 0
for vehicle in sorted(combat):
    camo = [(m, s, mat) for m, s, mat in rows.get(vehicle, []) if mat in material_texture]
    missing = [(m, s, mat) for m, s, mat in camo if material_texture[mat] not in applied]
    marked = [(m, s) for m, s, mat in camo if m in marked_meshes[material_texture[mat]]]
    status = "OK" if camo and not missing else ("NO CAMO SLOTS" if not camo else "MISSING")
    if status == "OK":
        ok += 1
    missing_total += len(missing)
    lines.append("%-8s %-60s camo=%d missing=%d marked=%d %s" % (
        status, vehicle.split("/")[-1], len(camo), len(missing), len(marked),
        ",".join(sorted({material_texture[mat] for _, _, mat in missing}))))
lines.insert(0, "vehicles %d ok %d missing slots %d applied textures %d" % (len(combat), ok, missing_total, len(applied)))
open(ROOT + "gap_report.txt", "w").write("\n".join(lines) + "\n")
print(lines[0])
for l in lines[1:]:
    if not l.startswith("OK") or " marked=0 " in l:
        print(l)
