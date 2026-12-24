"""band_spec.py + the read-only survey (ue_survey*.py) -> manifest.json: every material to make and every slot to set.
Refuses a spec entry whose Blueprint, component or slot does not exist."""
import json, os, sys
import band_spec as S
W = sys.argv[1]  # folder with inv.json, inv2.json, report.json
OUT = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/TeamBand"
inv, inv2, rep = (json.load(open(os.path.join(W, f))) for f in ("inv.json", "inv2.json", "source/report.json"))
if os.path.exists(os.path.join(W, "../source/report.json")):
    rep["actors"].update({k: v for k, v in json.load(open(os.path.join(W, "../source/report.json")))["actors"].items() if k not in rep["actors"]})
short = lambda p: p.split(".")[0].rsplit("/", 1)[1]
by_name = {p.rsplit("/", 1)[1]: p for p in inv["bps"]}
layouts = {k: v for k, v in inv2["layouts"].items() if isinstance(v, list)}
materials, blueprints = {}, []


def local(band, pin, z, scale):
    return [round((h - z) / scale, 4) for h in band] + [round(pin / scale, 4), round(0.5 / scale, 5)]


def band_material(source, bottom, top, pin, blur, gap):
    name = "MI_TB_%s_%s_%s" % (short(source).replace("MI_", "", 1), ("%g" % bottom).replace(".", "p").replace("-", "m"),
                               ("%g" % top).replace(".", "p").replace("-", "m")) + ("_Gap" if gap else "")
    entry = {"source": source if source.split(".")[0].rsplit("/", 1)[1] != source.split(".")[1] else source.split(".")[0], "bottom": bottom, "top": top, "pin": pin, "blur": blur, "gap": gap or (0, 0, 0)}
    assert materials.setdefault(name, entry) == entry, name
    return OUT + "/" + name


def transform(bp_path, component):
    parts = [c for c in rep["actors"][bp_path]["components"] if c["name"] == component and c["depth"] == 0]
    return parts[0]["loc"][2], parts[0]["scale"][2]


for name, bands in S.BUILDINGS.items():
    path = by_name[name]; info = inv["bps"][path]; entry = {"path": path, "slots": [], "damaged": {}, "flag": True}
    for component, band, pin, slots, gap in bands:
        comp = ([c for c in info["comps"] if c["name"] == component]
                or [c for c in rep["actors"][path]["components"] if c["name"] == component])[0]
        z, scale = transform(path, component); b, t, p, a = local(band, pin, z, scale)
        for slot in slots:
            source = comp["mats"][slot]
            entry["slots"].append([component, slot, source.split(".")[0], band_material(source, b, t, p, a, gap)])
            if component != S.B: continue
            hole = [d for d in info["damage"] if "damaged_materials" in d]
            chunk = [d for d in info["damage"] if "Chunk" in d["cls"]]
            if hole and slot < len(hole[0]["damaged_materials"]) and hole[0]["damaged_materials"][slot]:
                entry["damaged"][slot] = band_material(hole[0]["damaged_materials"][slot], b, t, p, a, gap); entry["kind"] = "hole"
            elif chunk:
                over = inv2["over"].get(path, []); lay = layouts[comp["mesh"]]
                m = (over[slot] if slot < len(over) else None) or (lay[slot] if slot < len(lay) else None)
                if m: entry["damaged"][slot] = band_material(m, b, t, p, a, gap); entry["kind"] = "chunk"
    blueprints.append(entry)
# the HQ
path = by_name[S.HQ]; hq = {"path": path, "slots": [], "damaged": {}, "flag": False, "mesh_slots": []}
forge = [m for k, m in json.load(open(os.path.join(W, "../source/report.json")))["meshes"].items() if "Forge_BuildingMeshNew" in k][0]
for slot in S.HQ_MESH_SLOTS:
    band = band_material(forge["slots"][slot], *S.HQ_BAND, S.TALL, 0.5, None); hq["mesh_slots"].append([slot, band])
    if slot in S.HQ_KEEP_CAMO: materials[short(band + ".")]["set"] = S.HQ_KEEP_CAMO[slot]
hq["deploy"] = S.HQ_DEPLOY
hqinv = {c["name"]: c for c in inv["bps"][path]["comps"]}
for component, band, pin, slots, gap in S.HQ_COMPONENTS:
    z, scale = transform(path, component); b, t, p, a = local(band, pin, z, scale)
    for slot in slots:
        source = hqinv[component]["mats"][slot]
        hq["slots"].append([component, slot, source.split(".")[0], band_material(source, b, t, p, a, gap)])
meshes = [[mesh, slot, source, band_material(source + "." + short(source + "."), *local(band, pin, 0, 1), None), bp]
          for mesh, (slot, source, band, pin, bp) in S.MESHES.items()]
same = [[by_name[c], by_name[p]] for c, p in S.SAME_AS_PARENT.items()]
json.dump({"folder": OUT, "materials": materials, "blueprints": blueprints, "hq": hq, "meshes": meshes, "same": same},
          open(os.path.join(W, "manifest.json"), "w"), indent=1)
lines = []
for e in blueprints + [dict(next(x for x in blueprints if x["path"] == p), path=c) for c, p in same]:
    own = [[S.B, s, src, m] for _, s, src, m, bp in meshes if bp in (e["path"].rsplit("/", 1)[1], S.SAME_AS_PARENT.get(e["path"].rsplit("/", 1)[1]))]
    built = ",".join("%s:%d=%s" % (c, s, m.rsplit("/", 1)[1]) for c, s, _, m in e["slots"] + own)
    hit = ",".join("%d=%s" % (s, m.rsplit("/", 1)[1]) for s, m in e["damaged"].items())
    lines.append("%s.%s_C|%s|%s" % (e["path"], e["path"].rsplit("/", 1)[1], built, hit))
open(os.path.join(W, "test_list.txt"), "w").write("\n".join(lines) + "\n")
sources = {}
for m in materials.values(): sources.setdefault(m["source"], 0); sources[m["source"]] += 1
print(len(materials), "materials from", len(sources), "sources;", len(blueprints), "Blueprints + HQ +", len(same), "children")
seen = {c for c, _ in same} | {e["path"] for e in blueprints} | {path}
print("not in scope:", sorted(p.rsplit("/", 1)[1] for p in inv["bps"] if p not in seen))
hqline = ["%s:%d=%s" % (c, s, m.rsplit("/", 1)[1]) for c, s, _, m in hq["slots"]] + ["BuildingMeshComp:%d=%s" % (s, m.rsplit("/", 1)[1]) for s, m in hq["mesh_slots"]]
open(os.path.join(W, "test_list.txt"), "a").write("%s.%s_C|%s|\n" % (path, S.HQ, ",".join(hqline)))
