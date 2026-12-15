"""Sets up the lamp beams (Docs/Units/FieldKit_SperberNightSight.md). Idempotent; run again after a failure.
Needs the C++ of 2026-12-15 (Tech_FieldKit_SperberNightSight, UTE_SperberNightSightKit) and the Blender output of
build_lamp_beams.py.

Steps (python setup_lamp_beams.py [step ...], default all):
  materials  M_LampHousing, MI_SperberLens (M_ZeissIRLens), MI_SperberBeam and MI_SearchlightBeam (M_ZeissIRBeam)
  meshes     SM_SperberLamp (housing, lens, beam) and SM_SearchlightBeam: no collision
  effect     TEBP_Ger_FieldKitSperberNightSight: LampMesh + a placement per Panther turret mesh (placements.json)
  icon       Source/Tools/FieldKits/icons/T_TechIcon_FieldKitSperberNightSight.png -> GerTech texture, when it exists
  buttons    research row (title, text, icon) in Buttons_DataTableb
  research   SperberNightSightKitResearch on the Medium Tank Factory's Schuerzen Rack, all German factions
  techmap    Tech_FieldKit_SperberNightSight -> TEBP in RTS_BP_PlayerController GetPlayerTechs
  truck      SearchlightBeam as a child of the truck turret's Searchlight spotlight (the turret graph re-attaches
             that spotlight to the turret mesh socket Beam at BeginPlay, so the beam turns with the lamp)
Throwaway headless editor (not the shared one); hold Saved/AgentLocks/debuggame_build.lockdir and
Saved/AgentLocks/fieldkit_shared_assets.lockdir while it runs:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -nullrhi
    -ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall
    "-ExecCmds=py <copy of this file>" -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding
Grep LAMP_SETUP and RTS_TECH_SETUP RESULT in the log.
"""
import json
import os
import sys
import traceback

import unreal

KIT_TECH = "Tech_FieldKit_SperberNightSight"
SOURCE_DIR = "D:/UE5Projects/RTS_Survival/Saved/ClaudeExports/LampBeams/final"
ZEISS_FOLDER = "/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/German/ZeissOptics"
EFFECT_FOLDER = "/Game/RTS_Survival/Blueprints/TechTree/GerTechs/FieldKits"
SPERBER_FOLDER = EFFECT_FOLDER + "/SperberNightSight"
TRUCK_FOLDER = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Sdkfz7_Flak"
TRUCK_TURRET = TRUCK_FOLDER + "/Turret/Ger_EmbTurret_Sdkfz7Flak_SearchlightTruck"
LAMP_MESH = SPERBER_FOLDER + "/SM_SperberLamp"
TRUCK_BEAM_MESH = TRUCK_FOLDER + "/Turret/SM_SearchlightBeam"
EFFECT_NAME = "TEBP_Ger_FieldKitSperberNightSight"
# Material slot -> material asset path, per mesh.
LAMP_SLOTS = {"SperberHousing": SPERBER_FOLDER + "/M_LampHousing",
              "SperberLens": SPERBER_FOLDER + "/MI_SperberLens",
              "SperberBeam": SPERBER_FOLDER + "/MI_SperberBeam"}
TRUCK_SLOTS = {"SearchlightBeam": TRUCK_FOLDER + "/Materials/MI_SearchlightBeam"}
HOUSING_COLOUR = unreal.LinearColor(0.075, 0.08, 0.068, 1.0)
HOUSING_ROUGHNESS = 0.6
HOUSING_METALLIC = 0.4
INFRARED = unreal.LinearColor(1.0, 0.09, 0.03, 1.0)
SPERBER_BEAM_INTENSITY = 0.1
SEARCHLIGHT_COLOUR = unreal.LinearColor(1.0, 0.92, 0.75, 1.0)
SEARCHLIGHT_BEAM_INTENSITY = 0.12
# The longest beam (the truck's) is 26 m; a longer import means a unit-scale error.
MAX_BEAM_LENGTH_CM = 3000.0

BUTTONS = "/Game/RTS_Survival/Blueprints/GameUI/ActionUI/Data/Buttons_DataTableb"
ICON = "/Game/RTS_Survival/Textures/GameUI/TechTree/GerTech/T_TechIcon_FieldKitSperberNightSight"
ICON_PNG = "D:/UE5Projects/RTS_Survival/Source/Tools/FieldKits/icons/T_TechIcon_FieldKitSperberNightSight.png"
PLACEHOLDER_ICON = "/Game/RTS_Survival/Textures/GameUI/TechTree/GerTech/T_TechIcon_FieldKitElectricTurretDrive"
RESEARCH_TITLE = "<Text_Title>Field Kit: Sperber Night Sight</>"
RESEARCH_TEXT = ("Every Panther D, Panther G and Panther II gets a Sperber infrared lamp on the commander's cupola. "
                 "\\n<Text_sExp>Field kit:</> fits the Panthers already in the field and every new one, for this "
                 "mission only")
RACK = ("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/MedFactory/SchuerzenRack/"
        "Ger_Bxp_MedFactorySchuerzenRack")
RESEARCH_COMPONENT = "SperberNightSightKitResearch"
# First free slot from this list; Recovery Crews already takes 10 on the rack.
PREFERRED_RESEARCH_SLOTS = (11, 9, 8, 7, 6, 5)
# Proposal: the other kits' price, until the owner sets this kit's.
RESEARCH_COSTS = {"Resource_Radixite": 900, "Resource_VehicleParts": 250}
GERMAN_FACTIONS = ("GER_BREAKTHROUGH_DOCTRINE", "GER_STRIKE_DIVISION", "GER_ITALIAN_FACTION")
CONTROLLER = "/Game/RTS_Survival/Blueprints/Player/RTS_BP_PlayerController"
TRUCK_BEAM_COMPONENT = "SearchlightBeam"
TRUCK_SPOTLIGHT_COMPONENT = "Searchlight"

FAILURES = []
MEL = unreal.MaterialEditingLibrary
ASSETS = unreal.EditorAssetLibrary


def log(message):
    unreal.log("LAMP_SETUP " + message)


def fail(message):
    FAILURES.append(message)
    unreal.log_error("LAMP_SETUP_FAIL " + message)


def enum_value(enum_class, cpp_name):
    wanted = cpp_name.replace("_", "").lower()
    for attribute in dir(enum_class):
        if attribute.isupper() and attribute.replace("_", "").lower() == wanted:
            return getattr(enum_class, attribute)
    raise RuntimeError(f"{enum_class.__name__} has no {cpp_name}; is this editor running the new C++?")


def save(path, label):
    if not ASSETS.save_asset(path.split(".")[0], only_if_is_dirty=False):
        fail(f"save {label} ({path}) - another editor probably has it loaded")
        return False
    log(f"saved {label}")
    return True


def import_file(filename, folder, name, options=None):
    task = unreal.AssetImportTask()
    task.filename = filename
    task.destination_path = folder
    task.destination_name = name
    task.replace_existing = True
    task.automated = True
    task.save = False
    if options is not None:
        task.options = options
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    return unreal.load_asset(f"{folder}/{name}")


# ---- materials --------------------------------------------------------------------------------------------------------

def create_or_load(path, asset_class, factory):
    if ASSETS.does_asset_exist(path):
        return unreal.load_asset(path)
    folder, name = path.rsplit("/", 1)
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, asset_class, factory)


def build_housing_material():
    path = LAMP_SLOTS["SperberHousing"]
    material = create_or_load(path, unreal.Material, unreal.MaterialFactoryNew())
    MEL.delete_all_material_expressions(material)
    colour = MEL.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -500, -100)
    colour.set_editor_property("parameter_name", "Colour")
    colour.set_editor_property("default_value", HOUSING_COLOUR)
    for parameter, value, y, target in (("Roughness", HOUSING_ROUGHNESS, 100, unreal.MaterialProperty.MP_ROUGHNESS),
                                        ("Metallic", HOUSING_METALLIC, 250, unreal.MaterialProperty.MP_METALLIC)):
        node = MEL.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -500, y)
        node.set_editor_property("parameter_name", parameter)
        node.set_editor_property("default_value", value)
        MEL.connect_material_property(node, "", target)
    MEL.connect_material_property(colour, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.recompile_material(material)
    save(path, "M_LampHousing")


def build_instance(path, parent, vectors, scalars):
    instance = create_or_load(path, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(instance, unreal.load_asset(parent))
    for name, value in vectors.items():
        MEL.set_material_instance_vector_parameter_value(instance, name, value)
    for name, value in scalars.items():
        MEL.set_material_instance_scalar_parameter_value(instance, name, value)
    save(path, path.split("/")[-1])


def step_materials():
    build_housing_material()
    build_instance(LAMP_SLOTS["SperberLens"], ZEISS_FOLDER + "/M_ZeissIRLens", {"LampColor": INFRARED}, {})
    build_instance(LAMP_SLOTS["SperberBeam"], ZEISS_FOLDER + "/M_ZeissIRBeam", {"LampColor": INFRARED},
                   {"BeamIntensity": SPERBER_BEAM_INTENSITY})
    build_instance(TRUCK_SLOTS["SearchlightBeam"], ZEISS_FOLDER + "/M_ZeissIRBeam", {"LampColor": SEARCHLIGHT_COLOUR},
                   {"BeamIntensity": SEARCHLIGHT_BEAM_INTENSITY})


# ---- meshes -----------------------------------------------------------------------------------------------------------

def fbx_options():
    options = unreal.FbxImportUI()
    options.set_editor_property("import_mesh", True)
    options.set_editor_property("import_as_skeletal", False)
    options.set_editor_property("import_materials", False)
    options.set_editor_property("import_textures", False)
    options.set_editor_property("import_animations", False)
    options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    data = options.get_editor_property("static_mesh_import_data")
    data.set_editor_property("combine_meshes", True)
    data.set_editor_property("auto_generate_collision", False)
    data.set_editor_property("generate_lightmap_u_vs", False)
    data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    return options


def import_mesh(path, slots):
    folder, name = path.rsplit("/", 1)
    mesh = import_file(f"{SOURCE_DIR}/{name}.fbx", folder, name, fbx_options())
    if mesh is None:
        fail(f"mesh import {name}")
        return
    materials = mesh.get_editor_property("static_materials")
    names = [str(material.get_editor_property("material_slot_name")) for material in materials]
    for slot_name, material_path in slots.items():
        if slot_name not in names:
            fail(f"{name} has no slot {slot_name} (slots {names})")
            continue
        mesh.set_material(names.index(slot_name), unreal.load_asset(material_path))
    box = mesh.get_bounding_box()
    log(f"{name} slots {names} bounds {box.min} .. {box.max}")
    if box.max.x > MAX_BEAM_LENGTH_CM:
        fail(f"{name} is {box.max.x:.0f} cm long: the FBX scale is off (build_lamp_beams.py global_scale must be 1)")
    save(path, name)


def step_meshes():
    import_mesh(LAMP_MESH, LAMP_SLOTS)
    import_mesh(TRUCK_BEAM_MESH, TRUCK_SLOTS)


# ---- gameplay assets --------------------------------------------------------------------------------------------------

def make_placements():
    with open(f"{SOURCE_DIR}/placements.json") as handle:
        measured = json.load(handle)
    placements = []
    for turret, spec in measured.items():
        turret_mesh = unreal.load_asset(spec["asset"])
        if turret_mesh is None:
            fail(f"turret mesh {spec['asset']} not found")
            continue
        location = unreal.Vector(*spec["location_cm"])
        rotation = unreal.Rotator(roll=0.0, pitch=spec["pitch_degrees"], yaw=0.0)
        placement = unreal.SperberLampPlacement()
        placement.set_editor_property("turret_mesh", turret_mesh)
        placement.set_editor_property("lamp_transform", unreal.Transform(location, rotation, unreal.Vector(1, 1, 1)))
        placements.append(placement)
        log(f"placement {turret} at {location}")
    return placements


def step_effect():
    path = f"{EFFECT_FOLDER}/{EFFECT_NAME}"
    if ASSETS.does_asset_exist(path):
        blueprint = unreal.load_asset(path)
    else:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", unreal.TE_SperberNightSightKit)
        blueprint = unreal.AssetToolsHelpers.get_asset_tools().create_asset(EFFECT_NAME, EFFECT_FOLDER, unreal.Blueprint,
                                                                            factory)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(blueprint))
    cdo.set_editor_property("lamp_mesh", unreal.load_asset(LAMP_MESH))
    cdo.set_editor_property("placements", make_placements())
    blueprint.modify()
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(blueprint))
    kept = cdo.get_editor_property("lamp_mesh") is not None and len(cdo.get_editor_property("placements")) == 3
    if cdo.get_editor_property("Technology") != enum_value(unreal.Technology, KIT_TECH) or not kept:
        fail(f"{EFFECT_NAME} technology={cdo.get_editor_property('Technology')} kept_settings={kept}")
        return
    save(path, EFFECT_NAME)


def step_icon():
    if not os.path.exists(ICON_PNG):
        log(f"icon {ICON_PNG} not composed yet; the research button keeps the placeholder")
        return
    texture = import_file(ICON_PNG, ICON.rsplit("/", 1)[0], ICON.split("/")[-1])
    if not texture:
        fail(f"icon import {ICON_PNG}")
        return
    texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_BC7)
    texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    texture.set_editor_property("never_stream", True)
    texture.set_editor_property("srgb", True)
    save(ICON, ICON.split("/")[-1])


def text_value(text):
    return '"' + text.replace('"', "'") + '"'


def step_buttons():
    table = unreal.load_asset(BUTTONS)
    rows = json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))
    research = next(row for row in rows if row["Name"] == "IdResearchTechnology")
    icon = ICON if ASSETS.does_asset_exist(ICON) else PLACEHOLDER_ICON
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
    log(f"research row key {key} icon {icon_name}")
    save(BUTTONS, "Buttons_DataTableb")


def gather(blueprint):
    """(variable name, template, inherited, handle) for every component of the Blueprint."""
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    library = unreal.SubobjectDataBlueprintFunctionLibrary
    result = []
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(blueprint):
        data = library.get_data(handle)
        template = library.get_object(data)
        if template is not None:
            result.append((str(library.get_variable_name(data)), template, bool(library.is_inherited_component(data)),
                           handle))
    return result


def add_component(blueprint, component_class, name, parent_name=None):
    entries = gather(blueprint)
    for variable_name, template, inherited, _ in entries:
        if not inherited and (variable_name == name or template.get_name().startswith(name)):
            return template
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    parents = [handle for variable_name, _, _, handle in entries if variable_name == parent_name]
    if parent_name and not parents:
        fail(f"{blueprint.get_name()} has no component {parent_name}; components {[e[0] for e in entries]}")
        return None
    params = unreal.AddNewSubobjectParams()
    params.set_editor_property("parent_handle", parents[0] if parents else
                               subsystem.k2_gather_subobject_data_for_blueprint(blueprint)[0])
    params.set_editor_property("new_class", component_class)
    params.set_editor_property("blueprint_context", blueprint)
    handle, reason = subsystem.add_new_subobject(params)
    if not unreal.SubobjectDataBlueprintFunctionLibrary.is_handle_valid(handle):
        fail(f"add {name} to {blueprint.get_name()}: {reason}")
        return None
    subsystem.rename_subobject(handle, unreal.Text(name))
    return unreal.SubobjectDataBlueprintFunctionLibrary.get_object(
        unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle))


def used_slots(blueprint):
    slots = set()
    for name, template, _, _ in gather(blueprint):
        if name.startswith(RESEARCH_COMPONENT):
            continue
        try:
            settings_map = template.get_editor_property("TechAbilitySettingsPerFaction")
        except Exception:  # noqa: BLE001 - most components have no research settings
            continue
        for settings in settings_map.values():
            slots.add(settings.get_editor_property("PreferredAbilityIndex"))
        log(f"rack {name} research slots {sorted(slots)}")
    return slots


def step_research():
    blueprint = unreal.load_asset(RACK)
    taken = used_slots(blueprint)
    free = [slot for slot in PREFERRED_RESEARCH_SLOTS if slot not in taken]
    if not free:
        fail(f"Schuerzen Rack has no free slot among {PREFERRED_RESEARCH_SLOTS} (taken {sorted(taken)})")
        return
    slot = free[0]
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
        settings.set_editor_property("PreferredAbilityIndex", slot)
        settings.set_editor_property("TechnologyData", data)
        settings_map[getattr(unreal.RTSFaction, faction)] = settings
    template.set_editor_property("TechAbilitySettingsPerFaction", settings_map)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    log(f"schuerzen rack research slot {slot} factions {GERMAN_FACTIONS}")
    save(RACK, "Ger_Bxp_MedFactorySchuerzenRack")


def step_techmap():
    effect = f"{EFFECT_FOLDER}/{EFFECT_NAME}.{EFFECT_NAME}_C"
    command = f"RTS.TechSetup.AddMakeMapEntries {CONTROLLER} GetPlayerTechs {KIT_TECH}={effect}"
    unreal.SystemLibrary.execute_console_command(None, command)
    log("techmap command sent; see RTS_TECH_SETUP RESULT in the log")


def step_truck():
    blueprint = unreal.load_asset(TRUCK_TURRET)
    names = [name for name, _, _, _ in gather(blueprint)]
    if TRUCK_SPOTLIGHT_COMPONENT not in names:
        fail(f"truck turret has no {TRUCK_SPOTLIGHT_COMPONENT}; components {sorted(names)}")
        return
    # A child of the spotlight: the beam starts at the lens and points where the light points, wherever the turret's
    # BeginPlay graph re-attaches the spotlight (turret mesh socket Beam, to follow the yaw). No offsets of its own.
    beam = add_component(blueprint, unreal.StaticMeshComponent, TRUCK_BEAM_COMPONENT, TRUCK_SPOTLIGHT_COMPONENT)
    if beam is None:
        return
    beam.set_editor_property("static_mesh", unreal.load_asset(TRUCK_BEAM_MESH))
    beam.set_editor_property("relative_location", unreal.Vector(0.0, 0.0, 0.0))
    beam.set_editor_property("relative_rotation", unreal.Rotator(0.0, 0.0, 0.0))
    beam.set_collision_profile_name("NoCollision")
    beam.set_editor_property("generate_overlap_events", False)
    beam.set_editor_property("can_ever_affect_navigation", False)
    beam.set_editor_property("cast_shadow", False)
    beam.set_editor_property("receives_decals", False)
    beam.set_editor_property("use_attach_parent_bound", False)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    log(f"truck beam under {TRUCK_SPOTLIGHT_COMPONENT}")
    save(TRUCK_TURRET, "Ger_EmbTurret_Sdkfz7Flak_SearchlightTruck")


STEPS = {"materials": step_materials, "meshes": step_meshes, "effect": step_effect, "icon": step_icon,
         "buttons": step_buttons, "research": step_research, "techmap": step_techmap, "truck": step_truck}
ORDER = ["materials", "meshes", "effect", "icon", "buttons", "research", "techmap", "truck"]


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
