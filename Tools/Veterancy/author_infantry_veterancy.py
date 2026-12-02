"""Authors the infantry level-up (veterancy) behaviours and assigns them to BP_SquadController's ExperienceComponent.
Profile "Rifleman drill" (owner pick 2026-12-02):
  L1 accuracy +10% | L2 walk speed +10% | L3 reload 20% faster | L4 health +20% | L5 damage +15% and vision +15%
UI fields (title, buff type, lifetime, stacking, animated feedback) are copied from BP_Beh_RegularTankExpLvlN.
Run in the live editor through UECP execute_python as inline code (Tools/Veterancy/run_py.py), never `py <file>`.
Writes a report to Saved/VeterancyAuthor.json; saves only the assets it touches.
"""
import json
import unreal

FOLDER = "/Game/RTS_Survival/Blueprints/Behaviours/VeterancyAndExperience/Infantry"
TANK = "/Game/RTS_Survival/Blueprints/Behaviours/VeterancyAndExperience/Tanks/RegularTank/BP_Beh_RegularTankExpLvl%d"
SQUAD_BP = "/Game/RTS_Survival/Blueprints/Squads/BP_SquadController"
REPORT = "D:/UE5Projects/RTS_Survival/Saved/VeterancyAuthor.json"

# (weapon multipliers, squad stat multipliers, display text)
LEVELS = [
    ({"accuracy_mlt": 1.10}, {}, "Gains <Text_sExp>+10%</> weapon accuracy"),
    ({}, {"squad_movement_speed_multiplier": 1.10}, "Gains <Text_sExp>+10%</> movement speed"),
    ({"reload_speed_mlt": 0.80}, {}, "Gains <Text_sExp>+20%</> weapon reload speed"),
    ({}, {"health_multiplier": 1.20}, "Gains <Text_sExp>+20%</> health"),
    ({"damage_mlt": 1.15}, {"vision_radius_multiplier": 1.15},
     "Gains <Text_sExp>+15%</> damage and <Text_sExp>+15%</> vision radius"),
]
COPIED_FIELDS = ["m_title_text", "m_buff_type", "behaviour_life_time", "behaviour_stack_rule", "m_max_stack_count",
                 "animated_text_settings", "animated_icon_settings"]

report = {"created": [], "classes": [], "errors": []}
tools = unreal.AssetToolsHelpers.get_asset_tools()
parent = unreal.load_class(None, "/Script/RTS_Survival.SquadExperienceBehaviour")


def class_path(name):
    return "%s/%s.%s_C" % (FOLDER, name, name)


def get_or_create_behaviour(name):
    path = "%s/%s" % (FOLDER, name)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.load_asset(path)
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", parent)
    blueprint = tools.create_asset(name, FOLDER, unreal.Blueprint, factory)
    report["created"].append(path)
    return blueprint


def author_level(level_index):
    weapon_mlts, stat_mlts, display_text = LEVELS[level_index]
    level = level_index + 1
    name = "BP_Beh_InfantryExpLvl%d" % level
    blueprint = get_or_create_behaviour(name)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    cdo = unreal.get_default_object(unreal.load_object(None, class_path(name)))
    tank_name = TANK % level
    tank_cdo = unreal.get_default_object(unreal.load_object(None, tank_name + "." + tank_name.split("/")[-1] + "_C"))
    for field in COPIED_FIELDS:
        cdo.set_editor_property(field, tank_cdo.get_editor_property(field))
    cdo.set_editor_property("behaviour_icon", getattr(unreal.BehaviourIcon, "INF_VETERANCY%d" % level))
    cdo.set_editor_property("m_display_text", display_text)
    multipliers = cdo.get_editor_property("behaviour_weapon_multipliers")
    for field, value in weapon_mlts.items():
        multipliers.set_editor_property(field, value)
    cdo.set_editor_property("behaviour_weapon_multipliers", multipliers)
    for field, value in stat_mlts.items():
        cdo.set_editor_property(field, value)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    unreal.EditorAssetLibrary.save_loaded_asset(blueprint, False)
    report["classes"].append(name)
    return unreal.load_object(None, class_path(name))


def assign_to_squad_controller(classes):
    blueprint = unreal.load_asset(SQUAD_BP)
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(blueprint):
        data = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle)
        template = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(data)
        if template is None or template.get_class().get_name() != "RTSExperienceComp":
            continue
        template.set_editor_property("level_up_behaviour_per_level", classes)
        report["squad_controller_levels"] = [c.get_name() for c in
                                             template.get_editor_property("level_up_behaviour_per_level")]
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    unreal.EditorAssetLibrary.save_loaded_asset(blueprint, False)
    # Read back from the generated class default, which is what spawned squads copy.
    controller_cdo = unreal.get_default_object(unreal.load_object(None, SQUAD_BP + ".BP_SquadController_C"))
    for component in controller_cdo.get_components_by_class(unreal.RTSExperienceComp):
        report["cdo_levels"] = [c.get_name() for c in component.get_editor_property("level_up_behaviour_per_level")]


try:
    dirty = [p.get_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()]
    report["dirty_before"] = [p for p in dirty if "BP_SquadController" in p or "VeterancyAndExperience" in p]
    if report["dirty_before"]:
        raise RuntimeError("unsaved edits by someone else on: %s" % report["dirty_before"])
    authored = [author_level(index) for index in range(len(LEVELS))]
    assign_to_squad_controller(authored)
except Exception as error:
    report["errors"].append(repr(error))
with open(REPORT, "w", encoding="utf-8") as handle:
    json.dump(report, handle, indent=1)
