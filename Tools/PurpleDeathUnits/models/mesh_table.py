"""Writes Saved/PurpleFaction/units/models/mesh_table.json from Meshes/<Unit>.json. Plain Python: python mesh_table.py"""
import glob
import json
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from unit_common import BODIES, ROOT, SCREEN, asset, material

table = {"_": "cm, +X forward, +Z up, rest pose. Made by Source/Tools/PurpleDeathUnits/models/mesh_table.py from the same files as the assets. "
              "head: glass ellipsoid; fringe tips: where each hair stands on the ground."}
for path in sorted(glob.glob(ROOT + "Meshes/*.json")):
    d = json.load(open(path))
    n, p = d["name"], d["lods"][0]["p"]
    box = [[round(f(q[k] for q in p), 1) for k in range(3)] for f in (min, max)]
    slots = [{s: sum(1 for t in lod["s"] if d["slots"][t] == s) for s in d["slots"]} for lod in d["lods"]]
    table[n] = dict(mesh=asset(n, "SM" if d.get("static") else "SK"), skeleton=None if d.get("static") else asset(n, "SKEL"), physics=asset(n, "PHYS") if n in BODIES else None, bodies=BODIES.get(n),
                    triangles=[len(q["t"]) for q in d["lods"]], vertices=[len(q["p"]) for q in d["lods"]], screen_sizes=SCREEN[n], triangles_per_slot=slots,
                    most_bones_a_vertex=max(len(w) for w in d["lods"][0]["w"]), bounds_min=box[0], bounds_max=box[1], size=[round(b - a, 1) for a, b in zip(*box)],
                    bones=[dict(name=b["name"], parent=b["parent"], at=b["at"]) for b in d["bones"]], legs=d["legs"],
                    sockets=[dict(name=s["name"], bone=s["bone"], at=s["at"], pitch=s["pitch"], yaw=s["yaw"]) for s in d["sockets"]],
                    head=d.get("head"), leader=d.get("leader"), cargo=d.get("cargo"), worm=d.get("worm"), lines=d.get("lines"), line_radius_cm=d.get("line_radius_cm"), fringe_tips=d.get("hair_tips_cm"), texture=d["texture"], materials={s: material(n, s) for s in d["slots"]})
    print(n, table[n]["triangles"], "bones", len(d["bones"]), "size", table[n]["size"], "low", box[0][2])
json.dump(table, open(ROOT + "mesh_table.json", "w"), indent=1)
