"""Probe for the BXP build: UECP actions (component add/edit), 53-K pit CDO PitExpansionType, PitDefense settings and
the air control tower's hole settings. Headless with UECP: run_wp.sh wp_probe4.py WP_DISABLE=Fab"""
import json

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishAI/WallPlatform/probe4.json"
BXP = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/"
res = {}
B = unreal.UECPScriptBridge
for q in ("add component", "component property", "delete component", "child actor", "set pin default",
          "compile blueprint", "class default", "duplicate"):
    try:
        res["search " + q] = str(B.search_actions(q))[:1500]
    except Exception as e:
        res["search " + q] = "ERR " + str(e)
for cat, act in (("blueprint", "add_component"), ("blueprint", "edit_component_property"),
                 ("blueprint", "delete_component"), ("blueprint", "set_component_transform"),
                 ("blueprint", "set_static_mesh_component")):
    try:
        res["doc " + act] = str(B.action_docs(cat, act))[:2500]
    except Exception as e:
        res["doc " + act] = "ERR " + str(e)

pit = unreal.load_asset(BXP + "Rus53KPit/Rus_BXP_53KPit")
cdo = unreal.get_default_object(pit.generated_class())
for n in ("PitExpansionType", "bEngageWhenPlaced", "DeathVfxLifetime", "DeathSpawnClassesToSkip"):
    try:
        v = cdo.get_editor_property(n)
        res["cdo " + n] = str(v)
    except Exception as e:
        res["cdo " + n] = "ERR " + str(e)[:120]
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)


def comp(bp, cls):
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        o = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(unreal.SubobjectDataBlueprintFunctionLibrary.get_data(h))
        if o and o.get_class().get_name() == cls:
            return o


pd = comp(pit, "PitDefenseComponent")
for n in ("M_CollisionSettings", "M_DestructionSettings"):
    try:
        res["pitdefense " + n] = str(pd.get_editor_property(n))
    except Exception as e:
        res["pitdefense " + n] = "ERR " + str(e)[:200]
act = unreal.load_asset(BXP + "RusBuildings/AirControlTower/Rus_Building_AirControlTower")
wh = comp(act, "WallHoleDamageComponent")
for n in ("HoleSettings", "GridSettings", "CollapseSettings", "MaskStorage", "DebrisMeshes"):
    res["act holes " + n] = str(wh.get_editor_property(n))
json.dump(res, open(OUT, "w"), indent=1)
unreal.log("WP_PROBE4 done")
