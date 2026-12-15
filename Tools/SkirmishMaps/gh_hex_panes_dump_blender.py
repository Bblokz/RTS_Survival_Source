import bpy, json, sys
out = sys.argv[sys.argv.index("--") + 1]
res = {}
for ob in bpy.data.objects:
    if not ob.name.startswith("SM_GH_Curtain") or ob.type != "MESH":
        continue
    me = ob.data
    mats = [m.name if m else "" for m in me.materials]
    polys = []
    for p in me.polygons:
        mn = mats[p.material_index] if p.material_index < len(mats) else ""
        if "Glass" not in mn:
            continue
        vs = [tuple(round(c, 4) for c in me.vertices[i].co) for i in p.vertices]
        polys.append({"n": len(vs), "area": round(p.area, 4), "c": [round(c, 4) for c in p.center],
                      "nrm": [round(c, 3) for c in p.normal], "v": vs})
    res[ob.name] = {"mats": mats, "polys": polys, "loc": list(ob.location), "rot": list(ob.rotation_euler)}
json.dump(res, open(out, "w"))
print("DUMPED", {k: len(v["polys"]) for k, v in res.items()})
