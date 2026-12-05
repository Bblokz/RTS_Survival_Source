"""Builds the Radix Fuel Injection field kit (Docs/Units/FieldKit_RadixFuelInjection.md). Idempotent; run again after a
failure. Needs the C++ of 2026-12-03 (UBehRadixFuelInjection, RTS.FieldKit.RadixFuelExhaust.Build).

Steps (python setup_field_kit_radix_fuel_injection.py [step ...], default all):
  vfx        radixite burst + overheat exhaust systems, copied from NS_ExhaustTank / NS_ExhaustTank_Single
             (RTS.FieldKit.RadixFuelExhaust.Build radix_fuel_exhaust_spec.json; the shared exhausts stay untouched)
  behaviour  BP_Beh_RadixFuelInjection (child of UBehRadixFuelInjection): exhaust looks per source exhaust
  effect     TEBP_Ger_FieldKitRadixFuelInjection (child of UTechBehaviourAbility): technology, vehicles, ability slot,
             cooldown, behaviour
  icon       imports icons/T_TechIcon_FieldKitRadixFuelInjection.png (owner's pick: option C, 2026-12-03) as the
             tech icon, UI texture settings
  buttons    research row and the EngineOverclocking (17) ability row in Buttons_DataTableb      [shared lock]
  research   research slot 10 on the Light Forge's Fuel Expansion, both German factions          [shared lock]
  techmap    Tech_FieldKit_RadixFuelInjection -> TEBP in RTS_BP_PlayerController GetPlayerTechs [shared lock]
Steps marked [shared lock] take Saved/AgentLocks/fieldkit_shared_assets.lockdir around their load-modify-save and
release it right after the save. Throwaway headless editor (not the shared one), holding the DebugGame lock:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -nullrhi
    -ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall
    "-ExecutePythonScript=D:/UE5Projects/RTS_Survival/Source/Tools/FieldKits/setup_field_kit_radix_fuel_injection.py"
    -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding
Grep FIELDKIT_SETUP in the log. A save fails while another editor holds the package (FIELDKIT_SETUP_FAIL).
"""
import contextlib
import json
import os
import sys
import time
import traceback

import unreal

KIT_TECH = "Tech_FieldKit_RadixFuelInjection"
KIT_FOLDER = "/Game/RTS_Survival/Blueprints/TechTree/GerTechs/FieldKits/RadixFuel"
EFFECT_NAME = "TEBP_Ger_FieldKitRadixFuelInjection"
BEHAVIOUR_NAME = "BP_Beh_RadixFuelInjection"
TANK_SUBTYPES = ("Tank_PzII_F", "Tank_Puma", "Tank_FlamePuma", "Tank_PzIII_J", "Tank_PzIII_J_Commander")
# Free on every kit vehicle (dumped 2026-12-03): 10 and 11 hold RapidFire / AdrenalineShot / OverpressureRounds /
# FireRockets / PulseRepair, 4 is the fallback of the RadixiteCannon's second behaviour, 14 is crew repair.
ABILITY_INDEX = 8
ABILITY_COOLDOWN_SECONDS = 45
ABILITY_TYPE = "EngineOverclocking"

TRACK_SMOKE = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/TrackSmoke"
# Source exhaust -> (burst look, overheat look); built by the vfx step into KIT_FOLDER.
EXHAUST_LOOKS = {
    f"{TRACK_SMOKE}/NS_ExhaustTank": ("NS_ExhaustTank_RadixBurst", "NS_ExhaustTank_Overheat"),
    f"{TRACK_SMOKE}/NS_ExhaustTank_Single": ("NS_ExhaustTank_Single_RadixBurst", "NS_ExhaustTank_Single_Overheat"),
}
VFX_SPEC = "D:/UE5Projects/RTS_Survival/Source/Tools/FieldKits/radix_fuel_exhaust_spec.json"

BUTTONS = "/Game/RTS_Survival/Blueprints/GameUI/ActionUI/Data/Buttons_DataTableb"
TECH_ICON = "/Game/RTS_Survival/Textures/GameUI/TechTree/GerTech/T_TechIcon_FieldKitRadixFuelInjection"
# Used until the picked tech icon is imported.
PLACEHOLDER_TECH_ICON = "/Game/RTS_Survival/Textures/GameUI/TechTree/GerTech/T_TechIcon_FasterHarvesterAnim"
ABILITY_ICON = "/Game/RTS_Survival/Textures/GameUI/Behaviours/GerTanks/T_Beh_EngineOverclocking"
RESEARCH_TITLE = "<Text_Title>Field Kit: Radix Fuel Injection</>"
RESEARCH_TEXT = ("Radixite injectors for light and medium engines. Every Pz II F, Puma and Pz III J (all variants) gets "
                 "the Radix Fuel Injection ability: +40% top speed for 15 seconds, then the engine overheats and runs "
                 "at half speed for 3 seconds. 45 second cooldown. \\n<Text_sExp>Field kit:</> fitted to vehicles "
                 "already on the field and to every new one, for this mission only")
ABILITY_TITLE = "<Text_Title>Radix Fuel Injection</>"
ABILITY_TEXT = ("Feeds radixite into the fuel: <Text_GBeh>+40% top speed</> for 15 seconds, then the engine overheats "
                "and the vehicle runs at <Text_Bad14>half speed</> for 3 seconds. \\n<Text_sExp>Cooldown:</> 45 s")

FUEL_EXPANSION = ("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Forge/RadixFuel/"
                  "Ger_Bxp_LFactoryFuelExpansion")
RESEARCH_COMPONENT = "RadixFuelInjectionKitResearch"
# The slot every field kit uses on its expansion.
RESEARCH_INDEX = 10
# Proposal: the MG 42 kit's price. The economy rule says no rebalancing without the owner's OK.
RESEARCH_COSTS = {"Resource_Radixite": 900, "Resource_VehicleParts": 250}
GERMAN_FACTIONS = ("GER_BREAKTHROUGH_DOCTRINE", "GER_STRIKE_DIVISION")
CONTROLLER = "/Game/RTS_Survival/Blueprints/Player/RTS_BP_PlayerController"

SHARED_LOCK = "D:/UE5Projects/RTS_Survival/Saved/AgentLocks/fieldkit_shared_assets.lockdir"
SHARED_LOCK_WAIT_SECONDS = 900
SHARED_LOCK_POLL_SECONDS = 5

FAILURES = []


def log(message):
    unreal.log("FIELDKIT_SETUP " + message)


def fail(message):
    FAILURES.append(message)
    unreal.log_error("FIELDKIT_SETUP_FAIL " + message)


@contextlib.contextmanager
def shared_assets_lock(label):
    """Holds the field-kit shared-asset lock (atomic mkdir) for one load-modify-save."""
    waited = 0
    while True:
        try:
            os.mkdir(SHARED_LOCK)
            break
        except FileExistsError:
            if waited >= SHARED_LOCK_WAIT_SECONDS:
                raise RuntimeError(f"shared asset lock busy for {waited}s ({label})")
            time.sleep(SHARED_LOCK_POLL_SECONDS)
            waited += SHARED_LOCK_POLL_SECONDS
    with open(os.path.join(SHARED_LOCK, "owner.txt"), "w") as owner:
        owner.write(f"radix fuel injection setup: {label} {time.ctime()}\n")
    log(f"shared lock taken ({label})")
    try:
        yield
    finally:
        with contextlib.suppress(OSError):
            os.remove(os.path.join(SHARED_LOCK, "owner.txt"))
        with contextlib.suppress(OSError):
            os.rmdir(SHARED_LOCK)
        log(f"shared lock released ({label})")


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


def child_blueprint(name, parent_class):
    path = f"{KIT_FOLDER}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.load_asset(path)
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", parent_class)
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, KIT_FOLDER, unreal.Blueprint, factory)


def step_vfx():
    if not os.path.exists(VFX_SPEC):
        fail(f"no vfx spec at {VFX_SPEC}")
        return
    unreal.SystemLibrary.execute_console_command(None, f"RTS.FieldKit.RadixFuelExhaust.Build {VFX_SPEC}")
    for burst, overheat in EXHAUST_LOOKS.values():
        for name in (burst, overheat):
            if not unreal.EditorAssetLibrary.does_asset_exist(f"{KIT_FOLDER}/{name}"):
                fail(f"vfx {name} missing after the build; see RTS_RADIXFUEL_VFX in the log")
    log("vfx built")


def step_behaviour():
    blueprint = child_blueprint(BEHAVIOUR_NAME, unreal.BehRadixFuelInjection)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(blueprint))
    looks_map = {}
    for source_path, (burst, overheat) in EXHAUST_LOOKS.items():
        source = unreal.load_asset(source_path)
        burst_system = unreal.load_asset(f"{KIT_FOLDER}/{burst}")
        overheat_system = unreal.load_asset(f"{KIT_FOLDER}/{overheat}")
        if source is None or burst_system is None or overheat_system is None:
            fail(f"exhaust look for {source_path} incomplete (run the vfx step first)")
            continue
        looks = unreal.RadixFuelExhaustLooks()
        looks.set_editor_property("BurstSystem", burst_system)
        looks.set_editor_property("OverheatSystem", overheat_system)
        looks_map[source] = looks
    cdo.set_editor_property("ExhaustLooksBySource", looks_map)
    # No compile after the CDO edits (as in the roof grenade setup): save the edited defaults as they are.
    unreal.EditorAssetLibrary.save_loaded_asset(blueprint, only_if_is_dirty=False)
    save(f"{KIT_FOLDER}/{BEHAVIOUR_NAME}", BEHAVIOUR_NAME)
    readback = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(blueprint))
    looks_saved = len(readback.get_editor_property("ExhaustLooksBySource"))
    if looks_saved != len(EXHAUST_LOOKS):
        fail(f"{BEHAVIOUR_NAME} has {looks_saved} exhaust looks after the save")
    log(f"{BEHAVIOUR_NAME} looks {looks_saved}")


def step_effect():
    behaviour_path = f"{KIT_FOLDER}/{BEHAVIOUR_NAME}"
    if not unreal.EditorAssetLibrary.does_asset_exist(behaviour_path):
        fail("effect needs the behaviour step first")
        return
    behaviour_class = unreal.BlueprintEditorLibrary.generated_class(unreal.load_asset(behaviour_path))
    blueprint = child_blueprint(EFFECT_NAME, unreal.TechBehaviourAbility)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(blueprint))
    cdo.set_editor_property("Technology", enum_value(unreal.Technology, KIT_TECH))
    cdo.set_editor_property("TanksToApplyTo", [enum_value(unreal.TankSubtype, name) for name in TANK_SUBTYPES])
    settings = unreal.ApplyBehaviourAbilitySettings()
    settings.set_editor_property("BehaviourAbility", enum_value(unreal.BehaviourAbilityType, ABILITY_TYPE))
    settings.set_editor_property("PreferredAbilityIndex", ABILITY_INDEX)
    settings.set_editor_property("bReplaceAbilityInPreferredSlot", False)
    settings.set_editor_property("Cooldown", ABILITY_COOLDOWN_SECONDS)
    settings.set_editor_property("BehaviourApplied", behaviour_class)
    cdo.set_editor_property("BehaviourAbilitySettings", settings)
    unreal.EditorAssetLibrary.save_loaded_asset(blueprint, only_if_is_dirty=False)
    save(f"{KIT_FOLDER}/{EFFECT_NAME}", EFFECT_NAME)
    saved = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(blueprint))
    readback = saved.get_editor_property("BehaviourAbilitySettings")
    if (saved.get_editor_property("Technology") != enum_value(unreal.Technology, KIT_TECH)
            or readback.get_editor_property("PreferredAbilityIndex") != ABILITY_INDEX
            or readback.get_editor_property("BehaviourApplied") != behaviour_class):
        fail(f"{EFFECT_NAME} readback differs")
    log(f"{EFFECT_NAME} tanks {list(saved.get_editor_property('TanksToApplyTo'))} slot "
        f"{readback.get_editor_property('PreferredAbilityIndex')} cooldown {readback.get_editor_property('Cooldown')}")


def text_value(text):
    return '"' + text.replace('"', "'") + '"'


def icon_value(path):
    name = path.split("/")[-1]
    return f"\"/Script/Engine.Texture2D'{path}.{name}'\""


def step_icon():
    png = os.path.join(os.path.dirname(os.path.abspath(__file__)), "icons", TECH_ICON.split("/")[-1] + ".png")
    task = unreal.AssetImportTask()
    task.filename = png
    task.destination_path = TECH_ICON.rsplit("/", 1)[0]
    task.destination_name = TECH_ICON.split("/")[-1]
    task.replace_existing = True
    task.automated = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = unreal.load_asset(TECH_ICON)
    if not texture:
        fail(f"tech icon import {png}")
        return
    texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_BC7)
    texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    texture.set_editor_property("never_stream", True)
    texture.set_editor_property("srgb", True)
    log(f"tech icon {texture.blueprint_get_size_x()}x{texture.blueprint_get_size_y()}")
    save(TECH_ICON, TECH_ICON.split("/")[-1])


def step_buttons():
    tech_icon = TECH_ICON if unreal.EditorAssetLibrary.does_asset_exist(TECH_ICON) else PLACEHOLDER_TECH_ICON
    if tech_icon != TECH_ICON:
        log(f"tech icon not imported yet, placeholder {PLACEHOLDER_TECH_ICON}")
    with shared_assets_lock("Buttons_DataTableb"):
        table = unreal.load_asset(BUTTONS)
        rows = json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))
        research = next(row for row in rows if row["Name"] == "IdResearchTechnology")
        research_key = str(int(enum_value(unreal.Technology, KIT_TECH).value))
        research["CustomTypeMapping"][research_key] = (
            f"(CustomTitle={text_value(RESEARCH_TITLE)},CustomDescription={text_value(RESEARCH_TEXT)},"
            f"CustomIcon={icon_value(tech_icon)})")
        behaviour = next(row for row in rows if row["Name"] == "IdApplyBehaviour")
        ability_key = str(int(enum_value(unreal.BehaviourAbilityType, ABILITY_TYPE).value))
        behaviour["CustomTypeMapping"][ability_key] = (
            f"(CustomTitle={text_value(ABILITY_TITLE)},CustomDescription={text_value(ABILITY_TEXT)},"
            f"CustomIcon={icon_value(ABILITY_ICON)})")
        if not unreal.DataTableFunctionLibrary.fill_data_table_from_json_string(table, json.dumps(rows)):
            fail("Buttons_DataTableb import")
            return
        check = {row["Name"]: row for row in
                 json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))}
        if (len(check) != len(rows) or research_key not in check["IdResearchTechnology"]["CustomTypeMapping"]
                or "Radix Fuel" not in check["IdApplyBehaviour"]["CustomTypeMapping"].get(ability_key, "")):
            fail("Buttons_DataTableb readback")
            return
        log(f"research row key {research_key}, ability row key {ability_key}")
        save(BUTTONS, "Buttons_DataTableb")


def research_slots_in_use(blueprint):
    """PreferredAbilityIndex of every other research component on the expansion, per faction."""
    used = []
    for name, template, _ in gather(blueprint):
        if template.get_class().get_name() != "ResearchTechnologyAbilityComp" or name.startswith(RESEARCH_COMPONENT):
            continue
        for faction, settings in template.get_editor_property("TechAbilitySettingsPerFaction").items():
            used.append((name, str(faction), settings.get_editor_property("PreferredAbilityIndex")))
    return used


def step_research():
    with shared_assets_lock("Ger_Bxp_LFactoryFuelExpansion"):
        blueprint = unreal.load_asset(FUEL_EXPANSION)
        # Other kits may live on this expansion too (the grenade launcher kit); only the slot must be free.
        clashes = [entry for entry in research_slots_in_use(blueprint) if entry[2] == RESEARCH_INDEX]
        if clashes:
            fail(f"fuel expansion slot {RESEARCH_INDEX} already used by {clashes}")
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
        log(f"fuel expansion research components {research}, other slots {research_slots_in_use(blueprint)}")
        save(FUEL_EXPANSION, "Ger_Bxp_LFactoryFuelExpansion")


def step_techmap():
    effect = f"{KIT_FOLDER}/{EFFECT_NAME}.{EFFECT_NAME}_C"
    command = f"RTS.TechSetup.AddMakeMapEntries {CONTROLLER} GetPlayerTechs {KIT_TECH}={effect}"
    with shared_assets_lock("RTS_BP_PlayerController"):
        unreal.SystemLibrary.execute_console_command(None, command)
    log("techmap command sent; see RTS_TECH_SETUP RESULT in the log")


STEPS = {"vfx": step_vfx, "behaviour": step_behaviour, "effect": step_effect, "icon": step_icon, "buttons": step_buttons,
         "research": step_research, "techmap": step_techmap}
ORDER = ["vfx", "behaviour", "effect", "icon", "buttons", "research", "techmap"]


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
