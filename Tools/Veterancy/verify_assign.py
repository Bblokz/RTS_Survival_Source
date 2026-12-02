import unreal, json
out = {"ok": [], "missing": [], "values": {}}
reg = unreal.AssetRegistryHelpers.get_asset_registry()
base = unreal.load_class(None, "/Script/RTS_Survival.SquadController")
flt = unreal.ARFilter(class_paths=[unreal.TopLevelAssetPath("/Script/Engine", "Blueprint")], package_paths=["/Game/RTS_Survival"], recursive_paths=True)
for ad in reg.get_assets(flt):
    tag = ad.get_tag_value("ParentClass") or ""
    native = ad.get_tag_value("NativeParentClass") or ""
    if "SquadController" not in native and "SquadController" not in tag:
        continue
    path = str(ad.package_name)
    name = str(ad.asset_name)
    cls = unreal.load_object(None, path + "." + name + "_C")
    if cls is None:
        continue
    cdo = unreal.get_default_object(cls)
    comps = cdo.get_components_by_class(unreal.RTSExperienceComp)
    lv = [c.get_name() for c in comps[0].get_editor_property("level_up_behaviour_per_level")] if comps else None
    (out["ok"] if lv and len(lv) == 5 and lv[0] == "BP_Beh_InfantryExpLvl1_C" else out["missing"]).append(name + " " + str(lv))
for i in range(1, 6):
    n = "BP_Beh_InfantryExpLvl%d" % i
    cdo = unreal.get_default_object(unreal.load_object(None, "/Game/RTS_Survival/Blueprints/Behaviours/VeterancyAndExperience/Infantry/%s.%s_C" % (n, n)))
    m = cdo.get_editor_property("behaviour_weapon_multipliers")
    out["values"][n] = {"icon": str(cdo.get_editor_property("behaviour_icon")), "title": cdo.get_editor_property("m_title_text"),
        "text": cdo.get_editor_property("m_display_text"), "hp": cdo.get_editor_property("health_multiplier"),
        "vision": cdo.get_editor_property("vision_radius_multiplier"), "speed": cdo.get_editor_property("squad_movement_speed_multiplier"),
        "acc": m.get_editor_property("accuracy_mlt"), "reload": m.get_editor_property("reload_speed_mlt"), "dmg": m.get_editor_property("damage_mlt"),
        "stack": str(cdo.get_editor_property("behaviour_stack_rule"))}
open("D:/UE5Projects/RTS_Survival/Saved/VeterancyVerify.json", "w", encoding="utf-8").write(json.dumps(out, indent=1))
