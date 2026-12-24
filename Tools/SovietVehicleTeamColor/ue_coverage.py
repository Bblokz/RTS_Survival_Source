"""Which mesh with a chevron place wears a material that can draw it: normal look (inventory.tsv) and veteran camo (DA_VeterancyCamo)."""
import json, sys, traceback, unreal
A = dict(a[2:].split("=", 1) for a in sys.argv[1:] if a.startswith("--") and "=" in a); W = "D:/UE5Projects/RTS_Survival/Saved/SovietVehicleTeamColor/"
R = {"log": [], "errors": [], "saved": {}}; P = json.load(open(W + "placements.json")); done = {x.split(".")[0] for x in json.load(open(W + "parents58.json"))}; C = {}
def base(p):
    if p not in C:
        m = unreal.load_asset(p) if isinstance(p, str) else p
        while isinstance(m, unreal.MaterialInstance): m = m.get_editor_property("parent")
        C[p] = m.get_path_name().split(".")[0] if m else None
    return C[p]
try:
    V = {}; vets = {}
    for s in unreal.load_asset("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/MasterMaterials/VeterancyCamo/DA_VeterancyCamo").get_editor_property("M_Swaps"):
        k = s.get_editor_property("camo_material")
        if k: vets[k.get_path_name()] = [m.get_path_name() for m in [s.get_editor_property("plain_veterancy_material")] + list(s.get_editor_property("marked_material_per_mesh").values()) if m]
    for l in open(W + "inventory.tsv"):
        r = l.rstrip("\n").split("\t")
        if len(r) < 7 or r[3] not in P: continue
        hit = base(r[5]) in done; v = V.setdefault(r[0].split(".")[-1], [set(), set(), set()])
        v[0 if hit else 1].add(r[3].split(".")[-1])
        if hit:
            for m in vets.get(r[5], []):
                if base(m) not in done: v[2].add(m.split(".")[-1])
    R["log"].append("%d vehicles carry a listed mesh" % len(V))
    for n, (y, no, vet) in sorted(V.items()):
        if not y: R["log"].append("NO CHEVRON %s %s" % (n, no))
        elif no - y: R["log"].append("part without: %s %s" % (n, sorted(no - y)))
        if vet: R["log"].append("veteran without: %s %s" % (n, sorted(vet)))
except Exception: R["errors"].append(traceback.format_exc())
json.dump(R, open(A["report"], "w"))
