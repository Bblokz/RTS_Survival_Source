"""Builds the Radixite Repair Cell field kit (Docs/Units/FieldKit_RadixRepairCell.md). Idempotent; run again after a
failure. Needs the C++ of 2026-12-03 (Tech_FieldKit_RadixRepairCell, UTE_RadixRepairCellKit,
URadixRepairCellComponent, URTSComponent::GetSecondsSinceLastCombatEvent).

Steps (python setup_field_kit_repair_cell.py [step ...], default all):
  mesh      import repair_cell/SM_FieldKit_RadixRepairCell.fbx into a FRESH asset (never over an existing one), no
            collision, materials: steel + radixite glow
  effect    TEBP_Ger_FieldKitRadixRepairCell (child of UTE_RadixRepairCellKit): cell mesh, repair numbers, one placement
            per hull mesh from repair_cell/repair_cell_placements.json
  icon      icons/T_TechIcon_FieldKitRadixRepairCell.png (the picked option) -> GerTech texture (UI, BC7, no mips);
            skipped while that file does not exist
  buttons   research row (title, text, icon) in Buttons_DataTableb
  research  research slot 12 on the Light Steel Forge's Radixite Reactor, both German factions
  techmap   Tech_FieldKit_RadixRepairCell -> TEBP in RTS_BP_PlayerController GetPlayerTechs
Throwaway headless editor (not the shared one); hold Saved/AgentLocks/debuggame_build.lockdir, and
Saved/AgentLocks/fieldkit_shared_assets.lockdir for buttons/research/techmap:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -nullrhi
    -ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall
    "-ExecutePythonScript=D:/UE5Projects/RTS_Survival/Source/Tools/FieldKits/setup_field_kit_repair_cell.py <steps>"
    -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding
Grep FIELDKIT_SETUP in the log. A save fails while another editor holds the package (FIELDKIT_SETUP_FAIL).
"""
import json
import os
import sys
import traceback

import unreal

KIT_TECH = "Tech_FieldKit_RadixRepairCell"
TOOLS = "D:/UE5Projects/RTS_Survival/Source/Tools/FieldKits/repair_cell"
CELL_FBX = TOOLS + "/SM_FieldKit_RadixRepairCell.fbx"
PLACEMENTS_JSON = TOOLS + "/repair_cell_placements.json"
CELL_FOLDER = "/Game/RTS_Survival/Blueprints/TechTree/GerTechs/FieldKits/RadixRepairCell"
CELL_MESH = CELL_FOLDER + "/SM_FieldKit_RadixRepairCell"
# Slot 0 steel, slot 1 radixite core.
# Existing materials only: tiling German field steel (works with the cell's own UVs, unlike the tank atlases) and the
# Radixite Reactor's own glass glow (parameter-only, no atlas UVs).
MATERIALS = {
    "Steel": "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared/"
             "M_BF_Crane_PaintedSteel",
    "RadixGlass": "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Forge/RadixReactor/"
                  "MI_SD_RadixiteGlow",
}
EFFECT_FOLDER = "/Game/RTS_Survival/Blueprints/TechTree/GerTechs/FieldKits"
EFFECT_NAME = "TEBP_Ger_FieldKitRadixRepairCell"
# Proposal (owner's economy rule: no rebalancing without their OK).
REPAIR_CEILING_FRACTION = 0.6
REPAIR_FRACTION_PER_SECOND = 0.02
OUT_OF_COMBAT_SECONDS = 10.0
BUTTONS = "/Game/RTS_Survival/Blueprints/GameUI/ActionUI/Data/Buttons_DataTableb"
ICON = "/Game/RTS_Survival/Textures/GameUI/TechTree/GerTech/T_TechIcon_FieldKitRadixRepairCell"
PLACEHOLDER_ICON = "/Game/RTS_Survival/Textures/GameUI/TechTree/GerTech/T_TechIcon_InfantryKit"
RESEARCH_TITLE = "<Text_Title>Field Kit: Radixite Repair Cell</>"
RESEARCH_TEXT = ("A radixite power cell on the engine deck of every Pz II F, Puma, Pz Jager Laser, Pz III J, "
                 "Pz III AA and Pz 38(t) R, variants included: after 10 s out of combat the vehicle repairs itself "
                 "up to 60% health. \\n<Text_sExp>Field kit:</> fitted to vehicles already built and to every new "
                 "one, for this mission only")
REACTOR = ("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Forge/RadixReactor/"
           "Ger_Bxp_LFactoryRadixiteReactor")
RESEARCH_COMPONENT = "RadixRepairCellKitResearch"
# Reactor slots: 10 MG 42 hatch gunner, 11 Electric Turret Drive, 12 this kit.
RESEARCH_INDEX = 12
# Proposal: the MG 42 kit's price, until the owner sets this kit's.
RESEARCH_COSTS = {"Resource_Radixite": 900, "Resource_VehicleParts": 250}
GERMAN_FACTIONS = ("GER_BREAKTHROUGH_DOCTRINE", "GER_STRIKE_DIVISION")
CONTROLLER = "/Game/RTS_Survival/Blueprints/Player/RTS_BP_PlayerController"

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


# ------------------------------------------------------------------------------------------------------------ mesh

def step_mesh():
    if not unreal.EditorAssetLibrary.does_asset_exist(CELL_MESH):
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", CELL_FBX)
        task.set_editor_property("destination_path", CELL_FOLDER)
        task.set_editor_property("destination_name", CELL_MESH.split("/")[-1])
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", False)
        task.set_editor_property("save", False)
        options = unreal.FbxImportUI()
        options.set_editor_property("import_mesh", True)
        options.set_editor_property("import_as_skeletal", False)
        options.set_editor_property("import_materials", False)
        options.set_editor_property("import_textures", False)
        options.set_editor_property("import_animations", False)
        mesh_data = options.get_editor_property("static_mesh_import_data")
        mesh_data.set_editor_property("auto_generate_collision", False)
        mesh_data.set_editor_property("combine_meshes", True)
        mesh_data.set_editor_property("generate_lightmap_u_vs", True)
        task.set_editor_property("options", options)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        log(f"imported {task.get_editor_property('imported_object_paths')}")
    else:
        log(f"{CELL_MESH} exists; not reimported (fresh assets only)")
    mesh = unreal.load_asset(CELL_MESH)
    if mesh is None:
        fail("cell mesh import")
        return
    # get_editor_property returns copies of the slot structs, so assign through UStaticMesh::SetMaterial.
    for index, slot in enumerate(mesh.get_editor_property("static_materials")):
        name = str(slot.get_editor_property("material_slot_name"))
        material_path = next((path for key, path in MATERIALS.items() if name.startswith(key)), None)
        material = unreal.load_asset(material_path) if material_path else None
        if material is None:
            fail(f"cell slot {name} has no material ({material_path})")
            continue
        mesh.set_material(index, material)
    static_materials = mesh.get_editor_property("static_materials")
    body_setup = mesh.get_editor_property("body_setup")
    if body_setup is not None:
        body_setup.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
    unreal.EditorStaticMeshLibrary.remove_collisions(mesh)
    box = mesh.get_bounding_box()
    log(f"cell bounds min {box.min} max {box.max} (expected about -26,-13,0 .. 27,13,25 cm)")
    log(f"cell slots {[(str(s.get_editor_property('material_slot_name')), s.get_editor_property('material_interface').get_name()) for s in static_materials]}")
    save(CELL_MESH, "SM_FieldKit_RadixRepairCell")


# ---------------------------------------------------------------------------------------------------------- effect

def make_transform(entry):
    location = unreal.Vector(*entry["location"])
    rotation = unreal.Rotator(roll=entry["rotation"][2], pitch=entry["rotation"][0], yaw=entry["rotation"][1])
    scale = entry.get("scale", 1.0)
    scale = unreal.Vector(*scale) if isinstance(scale, (list, tuple)) else unreal.Vector(scale, scale, scale)
    return unreal.Transform(location, rotation, scale)


def step_effect():
    path = f"{EFFECT_FOLDER}/{EFFECT_NAME}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        blueprint = unreal.load_asset(path)
    else:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", unreal.TE_RadixRepairCellKit)
        blueprint = unreal.AssetToolsHelpers.get_asset_tools().create_asset(EFFECT_NAME, EFFECT_FOLDER, unreal.Blueprint,
                                                                            factory)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(blueprint))
    settings = cdo.get_editor_property("CellSettings")
    settings.set_editor_property("CellMesh", unreal.load_asset(CELL_MESH))
    settings.set_editor_property("RepairCeilingFraction", REPAIR_CEILING_FRACTION)
    settings.set_editor_property("RepairFractionOfMaxHealthPerSecond", REPAIR_FRACTION_PER_SECOND)
    settings.set_editor_property("OutOfCombatSeconds", OUT_OF_COMBAT_SECONDS)
    placements = []
    for hull_path, entry in json.load(open(PLACEMENTS_JSON))["placements"].items():
        hull = unreal.load_asset(hull_path)
        if hull is None:
            fail(f"placement hull {hull_path} not found")
            continue
        placement = unreal.RadixRepairCellPlacement()
        placement.set_editor_property("HullMesh", hull)
        placement.set_editor_property("CellTransform", make_transform(entry))
        placements.append(placement)
    settings.set_editor_property("Placements", placements)
    cdo.set_editor_property("CellSettings", settings)
    excluded = []
    for class_path in json.load(open(PLACEMENTS_JSON)).get("excluded_classes", []):
        excluded.append(unreal.load_class(None, class_path))
    cdo.set_editor_property("ExcludedVehicleClasses", excluded)
    unreal.EditorAssetLibrary.save_loaded_asset(blueprint, only_if_is_dirty=False)
    log(f"{EFFECT_NAME}: {len(placements)} placements, excluded {len(excluded)}")
    save(path, EFFECT_NAME)
    if cdo.get_editor_property("Technology") != enum_value(unreal.Technology, KIT_TECH):
        fail(f"{EFFECT_NAME} technology is {cdo.get_editor_property('Technology')}")


# --------------------------------------------------------------------------------------------------------- buttons

def step_icon():
    """Imports the owner's pick (icons/T_TechIcon_FieldKitRadixRepairCell.png, copied from
    icons/compose_repair_cell_icon.py's output) as a new tech icon with the UI texture settings. Skips while no pick
    exists, so buttons keeps the placeholder."""
    png = os.path.join(os.path.dirname(os.path.abspath(__file__)), "icons", ICON.split("/")[-1] + ".png")
    if not os.path.isfile(png):
        log(f"icon skipped: no picked icon at {png}")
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
    log(f"research row key {key} keys now {sorted(next(r for r in check if r['Name'] == 'IdResearchTechnology')['CustomTypeMapping'])}")
    save(BUTTONS, "Buttons_DataTableb")


# -------------------------------------------------------------------------------------------------------- research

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
        log(f"reactor research {name} slots {slots}")
        if RESEARCH_INDEX in slots.values():
            fail(f"reactor research {name} already uses slot {RESEARCH_INDEX}")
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
    log(f"reactor research components {research}")
    save(REACTOR, "Ger_Bxp_LFactoryRadixiteReactor")


# --------------------------------------------------------------------------------------------------------- techmap

def step_techmap():
    effect = f"{EFFECT_FOLDER}/{EFFECT_NAME}.{EFFECT_NAME}_C"
    command = f"RTS.TechSetup.AddMakeMapEntries {CONTROLLER} GetPlayerTechs {KIT_TECH}={effect}"
    unreal.SystemLibrary.execute_console_command(None, command)
    log("techmap command sent; see RTS_TECH_SETUP RESULT in the log")


STEPS = {"mesh": step_mesh, "effect": step_effect, "icon": step_icon, "buttons": step_buttons,
         "research": step_research, "techmap": step_techmap}
ORDER = ["mesh", "effect", "icon", "buttons", "research", "techmap"]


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
