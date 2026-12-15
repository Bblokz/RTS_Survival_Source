"""Probe: components, CDO properties and event graph of the BXP template (Rus_BXP_53KPit) and the wall straight.
Headless (UECP plugin on): run_wp.sh wp_probe3.py UECP=1   -> Saved/SkirmishAI/WallPlatform/probe3.json"""
import json

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishAI/WallPlatform/probe3.json"
BXP = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/"
TARGETS = [BXP + "Rus53KPit/Rus_BXP_53KPit", BXP + "RusBuildings/Wall/Rus_Building_Wall_Soviet",
           BXP + "RusBuildings/AirControlTower/Rus_Building_AirControlTower"]
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
result = {}


def props(obj, names):
    out = {}
    for n in names:
        try:
            v = obj.get_editor_property(n)
            out[n] = v.get_path_name() if hasattr(v, "get_path_name") else str(v)
        except Exception as e:
            out[n] = "ERR " + str(e)[:80]
    return out


for path in TARGETS:
    bp = unreal.load_asset(path)
    entry = {"parent": None, "comps": []}
    handles = sds.k2_gather_subobject_data_for_blueprint(bp)
    for h in handles:
        data = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(h)
        obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(data)
        if obj is None:
            continue
        c = {"name": obj.get_name(), "class": obj.get_class().get_name()}
        if isinstance(obj, unreal.SceneComponent):
            c["loc"] = str(obj.get_editor_property("relative_location"))
            att = obj.get_attach_parent()
            c["parent"] = att.get_name() if att else None
        if isinstance(obj, unreal.ChildActorComponent):
            cls = obj.get_editor_property("child_actor_class")
            c["child"] = cls.get_path_name() if cls else None
        if isinstance(obj, unreal.StaticMeshComponent):
            m = obj.get_editor_property("static_mesh")
            c["mesh"] = m.get_path_name() if m else None
            c["mats"] = [x.get_path_name() if x else None for x in obj.get_editor_property("override_materials")]
        if obj.get_class().get_name() == "WallHoleDamageComponent":
            c["props"] = props(obj, ["WallMeshComponentName", "DamagedMaterials", "DebrisMeshes", "HoleSettings",
                                     "GridSettings", "MaskStorage", "CollapseSettings"])
        if obj.get_class().get_name() == "PitAdditionalTurretComponent":
            c["props"] = props(obj, ["M_ChildActorComponentName"])
        entry["comps"].append(c)
    cdo = unreal.get_default_object(bp.generated_class())
    entry["cdo"] = props(cdo, ["DeployAnimationData", "BehavioursWhenBuilt", "AimOffsetPoints", "BuildingExpansionType",
                               "M_BuildingExpansionType", "bUsesNavFootprint"])
    try:
        g = json.loads(unreal.UECPScriptBridge.dispatch("blueprint", "get_blueprint_graph",
                                                        json.dumps({"blueprint_path": path, "graph_name": "EventGraph",
                                                                    "detail": "full"})))
        nodes = g.get("nodes", g.get("result", {}).get("nodes", []))
        entry["graph"] = [{"id": n.get("id"), "op": n.get("op"), "title": n.get("title"),
                           "detail": n.get("detail"),
                           "pins": {p["name"]: p.get("default") for p in n.get("pins", []) if p.get("default")}}
                          for n in nodes]
        if not nodes:
            entry["graph_raw"] = str(g)[:3000]
    except Exception as e:
        entry["graph_err"] = str(e)
    result[path.split("/")[-1]] = entry
json.dump(result, open(OUT, "w"), indent=1)
unreal.log("WP_PROBE3 done " + str({k: len(v["comps"]) for k, v in result.items()}))
