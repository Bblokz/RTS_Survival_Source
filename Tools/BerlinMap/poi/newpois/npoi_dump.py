"""Live-map dump of the four new-POI footprints (2026-12-01): actors, instanced-mesh instances, decals per site.
Writes Saved/BerlinPOI/dump/<site>.json. Read-only."""
import json
import os
import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/dump/"
os.makedirs(OUT, exist_ok=True)
SITES = {  # x0, x1, y0, y1 (cm, generous margins)
    "boulevard": (-12500.0, 8500.0, -44000.0, -6000.0),
    "church": (-23500.0, -15300.0, -31500.0, -20000.0),
    "gasometer": (-1500.0, 10500.0, 28500.0, 41500.0),
    "harbour": (7500.0, 14500.0, -50500.0, -39000.0),
}
sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
acts = sub.get_all_level_actors()
res = {k: {"box": v, "actors": [], "instances": {}, "decals": []} for k, v in SITES.items()}
def inside(b, x, y):
    return b[0] <= x <= b[1] and b[2] <= y <= b[3]
for a in acts:
    try:
        loc = a.get_actor_location()
    except Exception:
        continue
    label = a.get_actor_label()
    cls = a.get_class().get_name()
    folder = str(a.get_folder_path())
    for k, b in SITES.items():
        if isinstance(a, unreal.LandscapeProxy) or "RecastNavMesh" in cls:
            continue
        ismcs = a.get_components_by_class(unreal.InstancedStaticMeshComponent)
        if ismcs:
            for c in ismcs:
                sm = c.get_editor_property("static_mesh")
                n = c.get_instance_count()
                for i in range(n):
                    t = c.get_instance_transform(i, True)
                    if inside(b, t.translation.x, t.translation.y):
                        key = "%s|%s|%s" % (label, c.get_name(), sm.get_name() if sm else None)
                        res[k]["instances"].setdefault(key, []).append(
                            [round(t.translation.x), round(t.translation.y), round(t.translation.z), i])
        if inside(b, loc.x, loc.y):
            entry = [label, cls, round(loc.x), round(loc.y), round(loc.z), round(a.get_actor_rotation().yaw, 1), folder]
            if isinstance(a, unreal.DecalActor):
                res[k]["decals"].append(entry)
            else:
                res[k]["actors"].append(entry)
for k, r in res.items():
    json.dump(r, open(OUT + k + ".json", "w"), indent=0)
    print(k, "actors", len(r["actors"]), "decals", len(r["decals"]), "instances",
          sum(len(v) for v in r["instances"].values()), "in", len(r["instances"]), "components")
