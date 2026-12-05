"""Builds the Burrower StG 44 field kit (Docs/Units/FieldKit_BurrowerStG44.md). Idempotent; run again after a
failure. Needs the C++ of 2026-12-03 (Tech_FieldKit_BurrowerStG44, UTE_BurrowerStG44Kit,
ASquadController::AddFieldKitSoldier, USquadReinforcementComponent::AddExpectedSquadUnitClass).

Steps (python setup_field_kit_burrower_stg44.py [step ...], default all):
  soldier   Ger_Inf_BurrowerKumpelSTG: copy of the Burrower MP 40 soldier with the StG 44 as its weapon
  effect    TEBP_Ger_FieldKitBurrowerStG44 (child of UTE_BurrowerStG44Kit)
  icon      icons/T_TechIcon_FieldKitBurrowerStG44.png -> GerTech texture (UI, BC7, no mips), when rendered
  buttons   research row (title, text, icon) in Buttons_DataTableb
  research  research slot 11 on the HQ's Harvester Hub (10 = Fast Unload), both German factions
  techmap   Tech_FieldKit_BurrowerStG44 -> TEBP in RTS_BP_PlayerController GetPlayerTechs (check map_returned=1)
Throwaway headless editor (not the shared one); hold Saved/AgentLocks/debuggame_build.lockdir and
Saved/AgentLocks/fieldkit_shared_assets.lockdir while it runs:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -nullrhi
    -ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall
    "-ExecCmds=py D:/UE5Projects/RTS_Survival/Source/Tools/FieldKits/setup_field_kit_burrower_stg44.py"
    -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding
Grep FIELDKIT_SETUP in the log. A save fails while another editor holds the package (FIELDKIT_SETUP_FAIL).
"""
import json
import sys
import traceback

import unreal

KIT_TECH = "Tech_FieldKit_BurrowerStG44"
EFFECT_FOLDER = "/Game/RTS_Survival/Blueprints/TechTree/GerTechs/FieldKits"
EFFECT_NAME = "TEBP_Ger_FieldKitBurrowerStG44"
BUTTONS = "/Game/RTS_Survival/Blueprints/GameUI/ActionUI/Data/Buttons_DataTableb"
ICON = "/Game/RTS_Survival/Textures/GameUI/TechTree/GerTech/T_TechIcon_FieldKitBurrowerStG44"
PLACEHOLDER_ICON = "/Game/RTS_Survival/Textures/GameUI/TechTree/GerTech/T_TechIcon_InfantryKit"
RESEARCH_TITLE = "<Text_Title>Field Kit: Burrower StG 44</>"
RESEARCH_TEXT = ("A cellar miner with an StG 44 joins every Scavenger squad as an extra soldier. "
                 "\\n<Text_sExp>Field kit:</> joins squads already in the field and every new one, "
                 "for this mission only")
REACTOR = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/HQ/HarvesterHub/Ger_Bxp_HQHarvesterHub"
RESEARCH_COMPONENT = "BurrowerStG44KitResearch"
# Harvester Hub slots: 10 Fast Unload, 11 this kit (owner pick, 2026-12-03).
RESEARCH_INDEX = 11
# Proposal: the other kits' price, until the owner sets this kit's.
RESEARCH_COSTS = {"Resource_Radixite": 900, "Resource_VehicleParts": 250}
GERMAN_FACTIONS = ("GER_BREAKTHROUGH_DOCTRINE", "GER_STRIKE_DIVISION")
CONTROLLER = "/Game/RTS_Survival/Blueprints/Player/RTS_BP_PlayerController"
BURROWERS = "/Game/RTS_Survival/Blueprints/Squads/Ger/Burrowers"
SOLDIER_SOURCE = BURROWERS + "/Ger_Inf_BurrowerKumpel"
SOLDIER = BURROWERS + "/Ger_Inf_BurrowerKumpelSTG"
STG44_WEAPON = "/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/German/STG44/Ger_Weapon_STG44"

FAILURES = []


def log(message):
    unreal.log("FIELDKIT_SETUP " + message)


def fail(message):
    FAILURES.append(message)
    unreal.log_error("FIELDKIT_SETUP_FAIL " + message)


def enum_value(enum_class, cpp_name):
    wanted = cpp_name.replace("_", "").lower()
    for attribute in dir(enum_class):
        if attribute.isupper() and attribute.replace("_", "").lower() == wanted:
            return getattr(enum_class, attribute)
    raise RuntimeError(f"{enum_class.__name__} has no {cpp_name}; is this editor running the new C++?")


def save(path, label):
    if not unreal.EditorAssetLibrary.save_asset(path.split(".")[0], only_if_is_dirty=False):
        fail(f"save {label} ({path}) - another editor probably has it loaded")
        return False
    log(f"saved {label}")
    return True


def gather(blueprint):
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    library = unreal.SubobjectDataBlueprintFunctionLibrary
    result = []
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(blueprint):
        data = library.get_data(handle)
        template = library.get_object(data)
        if template is not None:
            result.append((str(library.get_variable_name(data)), template, bool(library.is_inherited_component(data))))
    return result


def find_own_component(blueprint, name):
    for variable_name, template, inherited in gather(blueprint):
        if not inherited and (variable_name == name or template.get_name().startswith(name)):
            return template
    return None


def add_component(blueprint, component_class, name):
    template = find_own_component(blueprint, name)
    if template:
        return template
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    root = subsystem.k2_gather_subobject_data_for_blueprint(blueprint)[0]
    params = unreal.AddNewSubobjectParams()
    params.set_editor_property("parent_handle", root)
    params.set_editor_property("new_class", component_class)
    params.set_editor_property("blueprint_context", blueprint)
    handle, reason = subsystem.add_new_subobject(params)
    if not unreal.SubobjectDataBlueprintFunctionLibrary.is_handle_valid(handle):
        fail(f"add {name} to {blueprint.get_name()}: {reason}")
        return None
    subsystem.rename_subobject(handle, unreal.Text(name))
    return unreal.SubobjectDataBlueprintFunctionLibrary.get_object(
        unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle))


def find_component(blueprint, name):
    for variable_name, template, _ in gather(blueprint):
        if variable_name == name or template.get_name().startswith(name):
            return template
    return None


def find_component_override(blueprint, name):
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    library = unreal.SubobjectDataBlueprintFunctionLibrary
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(blueprint):
        data = library.get_data(handle)
        if str(library.get_variable_name(data)) == name:
            return library.get_object_for_blueprint(data, blueprint)
    return None


def step_soldier():
    """Copies the Burrower MP 40 soldier (cap-lamp miner body) and gives the copy the StG 44."""
    if not unreal.EditorAssetLibrary.does_asset_exist(SOLDIER):
        # Never delete and recreate: deleting a loaded Blueprint asks for confirmation and stalls a headless editor.
        log(f"duplicate {SOLDIER_SOURCE} -> {SOLDIER} "
            f"{bool(unreal.EditorAssetLibrary.duplicate_asset(SOLDIER_SOURCE, SOLDIER))}")
    blueprint = unreal.load_asset(SOLDIER)
    if blueprint is None:
        fail(f"no soldier Blueprint {SOLDIER}")
        return
    blueprint.modify()
    # The Weapon component is inherited: get_object would return the parent's template (the edit then never reaches
    # this Blueprint). get_object_for_blueprint returns, and creates if needed, this Blueprint's own override.
    weapon = find_component_override(blueprint, "Weapon")
    if weapon is None:
        fail("soldier has no Weapon child actor component")
        return
    weapon.set_editor_property("child_actor_class",
                               unreal.load_asset(STG44_WEAPON).generated_class())
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    weapon = find_component_override(blueprint, "Weapon")
    weapon_class = weapon.get_editor_property("child_actor_class")
    log(f"soldier weapon {weapon_class.get_name() if weapon_class else 'None'}")
    if weapon_class is None or weapon_class.get_name() != "Ger_Weapon_STG44_C":
        fail("soldier weapon did not take the StG 44")
        return
    save(SOLDIER, "Ger_Inf_BurrowerKumpelSTG")


def step_effect():
    path = f"{EFFECT_FOLDER}/{EFFECT_NAME}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        blueprint = unreal.load_asset(path)
    else:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", unreal.TE_BurrowerStG44Kit)
        blueprint = unreal.AssetToolsHelpers.get_asset_tools().create_asset(EFFECT_NAME, EFFECT_FOLDER, unreal.Blueprint,
                                                                            factory)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    save(path, EFFECT_NAME)
    cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(blueprint))
    if cdo.get_editor_property("Technology") != enum_value(unreal.Technology, KIT_TECH):
        fail(f"{EFFECT_NAME} technology is {cdo.get_editor_property('Technology')}")


def step_icon():
    """Imports the rendered icon (icons/<name>.png) as a tech icon with the UI texture settings, once it exists."""
    import os
    png = os.path.join(os.path.dirname(os.path.abspath(__file__)), "icons", ICON.split("/")[-1] + ".png")
    if not os.path.exists(png):
        log(f"icon {png} not rendered yet; the research button keeps the placeholder")
        return
    task = unreal.AssetImportTask()
    task.filename = png
    task.destination_path = ICON.rsplit("/", 1)[0]
    task.destination_name = ICON.split("/")[-1]
    task.replace_existing = True
    task.automated = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = unreal.load_asset(ICON)
    if not texture:
        fail(f"icon import {png}")
        return
    texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_BC7)
    texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    texture.set_editor_property("never_stream", True)
    texture.set_editor_property("srgb", True)
    log(f"icon {texture.blueprint_get_size_x()}x{texture.blueprint_get_size_y()}")
    save(ICON, ICON.split("/")[-1])


def text_value(text):
    return '"' + text.replace('"', "'") + '"'


def step_buttons():
    table = unreal.load_asset(BUTTONS)
    rows = json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))
    research = next(row for row in rows if row["Name"] == "IdResearchTechnology")
    icon = ICON if unreal.EditorAssetLibrary.does_asset_exist(ICON) else PLACEHOLDER_ICON
    if icon != ICON:
        log(f"icon {ICON} not imported yet; using placeholder {PLACEHOLDER_ICON}")
    icon_name = icon.split("/")[-1]
    key = str(int(enum_value(unreal.Technology, KIT_TECH).value))
    research["CustomTypeMapping"][key] = (
        f"(CustomTitle={text_value(RESEARCH_TITLE)},CustomDescription={text_value(RESEARCH_TEXT)},"
        f"CustomIcon=\"/Script/Engine.Texture2D'{icon}.{icon_name}'\")")
    if not unreal.DataTableFunctionLibrary.fill_data_table_from_json_string(table, json.dumps(rows)):
        fail("Buttons_DataTableb import")
        return
    check = json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))
    if len(check) != len(rows) or key not in next(r for r in check if r["Name"] == "IdResearchTechnology")[
            "CustomTypeMapping"]:
        fail("Buttons_DataTableb readback")
        return
    log(f"research row key {key}")
    save(BUTTONS, "Buttons_DataTableb")


def get_research_slots(template):
    """Returns {faction: PreferredAbilityIndex} of one research component."""
    slots = {}
    for faction, settings in template.get_editor_property("TechAbilitySettingsPerFaction").items():
        slots[str(faction)] = settings.get_editor_property("PreferredAbilityIndex")
    return slots


def step_research():
    blueprint = unreal.load_asset(REACTOR)
    # The reactor holds several field kits; only refuse a slot clash with another kit's research.
    for name, template, _ in gather(blueprint):
        if template.get_class().get_name() != "ResearchTechnologyAbilityComp" or name.startswith(RESEARCH_COMPONENT):
            continue
        slots = get_research_slots(template)
        log(f"harvester hub research {name} slots {slots}")
        if RESEARCH_INDEX in slots.values():
            fail(f"harvester hub research {name} already uses slot {RESEARCH_INDEX}")
            return
    template = add_component(blueprint, unreal.ResearchTechnologyAbilityComp, RESEARCH_COMPONENT)
    if template is None:
        return
    unit_cost = unreal.UnitCost()
    unit_cost.import_text("(ResourceCosts=(" + ",".join(f"({name}, {amount})" for name, amount in
                                                         RESEARCH_COSTS.items()) + "))")
    settings_map = template.get_editor_property("TechAbilitySettingsPerFaction")
    for faction in GERMAN_FACTIONS:
        data = unreal.new_object(unreal.ResearchTechnologyAbilityTechnologyData, outer=template)
        data.set_editor_property("technology", enum_value(unreal.Technology, KIT_TECH))
        data.set_editor_property("costs", unit_cost)
        settings = unreal.ResearchTechnologyAbilitySettings()
        settings.set_editor_property("PreferredAbilityIndex", RESEARCH_INDEX)
        settings.set_editor_property("TechnologyData", data)
        settings_map[getattr(unreal.RTSFaction, faction)] = settings
    template.set_editor_property("TechAbilitySettingsPerFaction", settings_map)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    research = [name for name, template_, _ in gather(blueprint)
                if template_.get_class().get_name() == "ResearchTechnologyAbilityComp"]
    log(f"harvester hub research components {research}")
    save(REACTOR, "Ger_Bxp_HQHarvesterHub")


def step_techmap():
    effect = f"{EFFECT_FOLDER}/{EFFECT_NAME}.{EFFECT_NAME}_C"
    command = f"RTS.TechSetup.AddMakeMapEntries {CONTROLLER} GetPlayerTechs {KIT_TECH}={effect}"
    unreal.SystemLibrary.execute_console_command(None, command)
    log("techmap command sent; see RTS_TECH_SETUP RESULT in the log")


STEPS = {"soldier": step_soldier, "effect": step_effect, "icon": step_icon, "buttons": step_buttons,
         "research": step_research, "techmap": step_techmap}
ORDER = ["soldier", "effect", "icon", "buttons", "research", "techmap"]


def main(arguments):
    selected = [argument for argument in arguments if argument in STEPS] or ORDER
    for step in selected:
        log(f"step {step}")
        try:
            STEPS[step]()
        except Exception:  # noqa: BLE001 - one failing step must not hide the others
            fail(f"step {step} raised {traceback.format_exc()}")
    log("RESULT " + ("PASS" if not FAILURES else "FAIL " + " | ".join(f[:300] for f in FAILURES)))


try:
    main(sys.argv[1:])
finally:
    if "--keep-open" not in sys.argv:
        unreal.SystemLibrary.quit_editor()
