"""Builds the Zeiss night optics field kit (Docs/Units/FieldKit_ZeissOptics.md). Idempotent; run again after a failure.
Needs the C++ of 2026-12-15 (Tech_FieldKit_ZeissOptics, UTE_ZeissOpticsKit, AInfantryWeaponMaster FieldKitMesh,
UResearchTechnologyAbilityTechnologyData RequiredBuilding) and the Blender output of build_zeiss_meshes.py.

Steps (python setup_zeiss_optics_kit.py [step ...], default all):
  textures   T_ZeissOptic_<gun>_BaseColor / _ORM from Saved/ClaudeExports/WeaponOptics/final
  materials  M_ZeissOptic (+ MI per gun), M_ZeissIRLens, M_ZeissIRBeam (additive, unlit, fades along the beam)
  meshes     SM_Weapon_MP44_Zeiss and SM_Ger_InfWeapon_FG42_Zeiss next to the defaults: no collision, the default
             mesh's sockets, slot 0 keeps the gun's own material; checks scale and orientation against the default
  weapons    Ger_Weapon_STG44 / Ger_Weapon_FG42: FieldKitMeshTechnology + FieldKitMesh
  effect     TEBP_Ger_FieldKitZeissOptics (child of UTE_ZeissOpticsKit)
  icon       Source/Tools/FieldKits/icons/T_TechIcon_FieldKitZeissOptics.png -> GerTech texture, when it exists
  buttons    research row (title, text, icon) in Buttons_DataTableb
  research   ZeissOpticsKitResearch on the barracks' Sniper Loft, all German factions, needs the Communication Center
  techmap    Tech_FieldKit_ZeissOptics -> TEBP in RTS_BP_PlayerController GetPlayerTechs (check RTS_TECH_SETUP RESULT)
  owners     logs which assets use the two weapon Blueprints (information only)
Throwaway headless editor (not the shared one); hold Saved/AgentLocks/debuggame_build.lockdir and
Saved/AgentLocks/fieldkit_shared_assets.lockdir while it runs:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -nullrhi
    -ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall
    "-ExecCmds=py <copy of this file>" -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding
Grep ZEISS_SETUP in the log.
"""
import json
import os
import sys
import traceback

import unreal

KIT_TECH = "Tech_FieldKit_ZeissOptics"
SOURCE_DIR = "D:/UE5Projects/RTS_Survival/Saved/ClaudeExports/WeaponOptics/final"
WEAPONS_ROOT = "/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/German"
OPTICS_FOLDER = WEAPONS_ROOT + "/ZeissOptics"
GUNS = {
    "StG44": {"default": WEAPONS_ROOT + "/STG44/Meshes/SM_Weapon_MP44",
              "zeiss": WEAPONS_ROOT + "/STG44/Meshes/SM_Weapon_MP44_Zeiss",
              "fbx": "SM_Weapon_MP44_Zeiss.fbx",
              "weapon": WEAPONS_ROOT + "/STG44/Ger_Weapon_STG44"},
    "FG42": {"default": WEAPONS_ROOT + "/FG42/Mesh/SM_Ger_InfWeapon_FG42",
             "zeiss": WEAPONS_ROOT + "/FG42/Mesh/SM_Ger_InfWeapon_FG42_Zeiss",
             "fbx": "SM_Ger_InfWeapon_FG42_Zeiss.fbx",
             "weapon": WEAPONS_ROOT + "/FG42/Ger_Weapon_FG42"},
}
WEAPON_SLOT = "WeaponAtlas"
OPTIC_SLOT = "ZeissOptic"
LENS_SLOT = "ZeissIRLens"
BEAM_SLOT = "ZeissIRBeam"
# A Zeiss mesh may differ from the default by this much (cm) where only the gun is (minimum X: the beam points to +X).
BOUNDS_TOLERANCE = 1.0
LAMP_COLOUR = unreal.LinearColor(1.0, 0.09, 0.03, 1.0)
LAMP_INTENSITY = 4.0
BEAM_INTENSITY = 0.25
BEAM_ALONG_FALLOFF = 1.8
BEAM_EDGE_FRESNEL = 2.0
BEAM_DEPTH_FADE = 40.0

EFFECT_FOLDER = "/Game/RTS_Survival/Blueprints/TechTree/GerTechs/FieldKits"
EFFECT_NAME = "TEBP_Ger_FieldKitZeissOptics"
BUTTONS = "/Game/RTS_Survival/Blueprints/GameUI/ActionUI/Data/Buttons_DataTableb"
ICON = "/Game/RTS_Survival/Textures/GameUI/TechTree/GerTech/T_TechIcon_FieldKitZeissOptics"
ICON_PNG = "D:/UE5Projects/RTS_Survival/Source/Tools/FieldKits/icons/T_TechIcon_FieldKitZeissOptics.png"
PLACEHOLDER_ICON = "/Game/RTS_Survival/Textures/GameUI/TechTree/GerTech/T_TechIcon_InfantryKit"
RESEARCH_TITLE = "<Text_Title>Field Kit: Zeiss Night Optics</>"
RESEARCH_TEXT = ("Every FG 42 and StG 44 gets a large Zeiss night optic with an infrared lamp. "
                 "\\n<Text_sExp>Needs:</> a Communication Center (tier 2)"
                 "\\n<Text_sExp>Field kit:</> fits the guns already in the field and every new one, for this mission only")
SNIPER_LOFT = ("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Barracks/SniperLoft/"
               "Ger_Bxp_BarracksSniperLoft")
RESEARCH_COMPONENT = "ZeissOpticsKitResearch"
# First free slot from this list; the loft's own abilities take the low slots.
PREFERRED_RESEARCH_SLOTS = (11, 10, 9, 8, 7, 6, 5)
# Proposal: the other kits' price, until the owner sets this kit's.
RESEARCH_COSTS = {"Resource_Radixite": 900, "Resource_VehicleParts": 250}
GERMAN_FACTIONS = ("GER_BREAKTHROUGH_DOCTRINE", "GER_STRIKE_DIVISION", "GER_ITALIAN_FACTION")
REQUIRED_BUILDING = "Nomadic_GerCommunicationCenter"
CONTROLLER = "/Game/RTS_Survival/Blueprints/Player/RTS_BP_PlayerController"

FAILURES = []
MEL = unreal.MaterialEditingLibrary
ASSETS = unreal.EditorAssetLibrary


def log(message):
    unreal.log("ZEISS_SETUP " + message)


def fail(message):
    FAILURES.append(message)
    unreal.log_error("ZEISS_SETUP_FAIL " + message)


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


# ---- textures ---------------------------------------------------------------------------------------------------------

def step_textures():
    for gun in GUNS:
        for suffix, srgb in (("BaseColor", True), ("ORM", False)):
            name = f"T_ZeissOptic_{gun}_{suffix}"
            texture = import_file(f"{SOURCE_DIR}/{name}.png", OPTICS_FOLDER, name)
            if texture is None:
                fail(f"texture import {name}")
                continue
            texture.set_editor_property("srgb", srgb)
            if not srgb:
                texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
            save(f"{OPTICS_FOLDER}/{name}", name)


# ---- materials --------------------------------------------------------------------------------------------------------

def new_material(name):
    path = f"{OPTICS_FOLDER}/{name}"
    if ASSETS.does_asset_exist(path):
        material = unreal.load_asset(path)
        MEL.delete_all_material_expressions(material)
        return material
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, OPTICS_FOLDER, unreal.Material,
                                                                   unreal.MaterialFactoryNew())


def expression(material, expression_class, x, y):
    return MEL.create_material_expression(material, expression_class, x, y)


def scalar(material, name, value, x, y):
    node = expression(material, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", value)
    return node


def vector(material, name, colour, x, y):
    node = expression(material, unreal.MaterialExpressionVectorParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", colour)
    return node


def multiply(material, a, a_out, b, b_out, x, y):
    node = expression(material, unreal.MaterialExpressionMultiply, x, y)
    MEL.connect_material_expressions(a, a_out, node, "A")
    MEL.connect_material_expressions(b, b_out, node, "B")
    return node


def build_optic_material():
    material = new_material("M_ZeissOptic")
    base = expression(material, unreal.MaterialExpressionTextureSampleParameter2D, -600, -100)
    base.set_editor_property("parameter_name", "BaseColor")
    base.set_editor_property("texture", unreal.load_asset(f"{OPTICS_FOLDER}/T_ZeissOptic_StG44_BaseColor"))
    orm = expression(material, unreal.MaterialExpressionTextureSampleParameter2D, -600, 200)
    orm.set_editor_property("parameter_name", "ORM")
    orm.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    orm.set_editor_property("texture", unreal.load_asset(f"{OPTICS_FOLDER}/T_ZeissOptic_StG44_ORM"))
    MEL.connect_material_property(base, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(orm, "R", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    MEL.connect_material_property(orm, "G", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(orm, "B", unreal.MaterialProperty.MP_METALLIC)
    MEL.recompile_material(material)
    save(f"{OPTICS_FOLDER}/M_ZeissOptic", "M_ZeissOptic")
    for gun in GUNS:
        name = f"MI_ZeissOptic_{gun}"
        path = f"{OPTICS_FOLDER}/{name}"
        instance = unreal.load_asset(path) if ASSETS.does_asset_exist(path) else \
            unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, OPTICS_FOLDER, unreal.MaterialInstanceConstant,
                                                                    unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(instance, material)
        for parameter in ("BaseColor", "ORM"):
            MEL.set_material_instance_texture_parameter_value(
                instance, parameter, unreal.load_asset(f"{OPTICS_FOLDER}/T_ZeissOptic_{gun}_{parameter}"))
        save(path, name)


def build_lens_material():
    material = new_material("M_ZeissIRLens")
    base = expression(material, unreal.MaterialExpressionConstant3Vector, -500, -150)
    base.set_editor_property("constant", unreal.LinearColor(0.05, 0.004, 0.006, 1.0))
    roughness = expression(material, unreal.MaterialExpressionConstant, -500, 0)
    roughness.set_editor_property("r", 0.1)
    colour = vector(material, "LampColor", LAMP_COLOUR, -700, 150)
    intensity = scalar(material, "LampIntensity", LAMP_INTENSITY, -700, 350)
    emissive = multiply(material, colour, "", intensity, "", -400, 200)
    MEL.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(material)
    save(f"{OPTICS_FOLDER}/M_ZeissIRLens", "M_ZeissIRLens")


def build_beam_material():
    """Fake lamp light: additive, unlit, brightest at the lens and the cone's centre, soft where it meets geometry."""
    material = new_material("M_ZeissIRBeam")
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    coordinates = expression(material, unreal.MaterialExpressionTextureCoordinate, -1400, 0)
    along_mask = expression(material, unreal.MaterialExpressionComponentMask, -1200, 0)
    along_mask.set_editor_property("r", False)
    along_mask.set_editor_property("g", True)
    MEL.connect_material_expressions(coordinates, "", along_mask, "")
    # Blender writes V = 0 at the lens; the FBX import flips V, so in Unreal V = 1 at the lens and 0 at the far end.
    remaining = along_mask
    falloff = expression(material, unreal.MaterialExpressionPower, -800, 0)
    falloff.set_editor_property("const_exponent", BEAM_ALONG_FALLOFF)
    MEL.connect_material_expressions(remaining, "", falloff, "Base")
    fresnel = expression(material, unreal.MaterialExpressionFresnel, -1000, 250)
    fresnel.set_editor_property("exponent", BEAM_EDGE_FRESNEL)
    facing = expression(material, unreal.MaterialExpressionOneMinus, -800, 250)
    MEL.connect_material_expressions(fresnel, "", facing, "")
    shape = multiply(material, falloff, "", facing, "", -600, 100)
    depth_fade = expression(material, unreal.MaterialExpressionDepthFade, -600, 350)
    depth_fade.set_editor_property("fade_distance_default", BEAM_DEPTH_FADE)
    soft_shape = multiply(material, shape, "", depth_fade, "", -400, 200)
    colour = vector(material, "LampColor", LAMP_COLOUR, -600, -250)
    intensity = scalar(material, "BeamIntensity", BEAM_INTENSITY, -600, -50)
    tint = multiply(material, colour, "", intensity, "", -400, -150)
    emissive = multiply(material, tint, "", soft_shape, "", -200, 0)
    MEL.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(material)
    save(f"{OPTICS_FOLDER}/M_ZeissIRBeam", "M_ZeissIRBeam")


def step_materials():
    build_optic_material()
    build_lens_material()
    build_beam_material()


# ---- meshes -----------------------------------------------------------------------------------------------------------

def fbx_options(uniform_scale):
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
    data.set_editor_property("import_uniform_scale", uniform_scale)
    data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    return options


def slot_index(mesh, slot_name):
    for index, material in enumerate(mesh.get_editor_property("static_materials")):
        if str(material.get_editor_property("material_slot_name")) == slot_name:
            return index
    return -1


def section_bounds(mesh, slot_name):
    """Min and max corner of the section that uses slot_name (section index = slot index after a fresh import)."""
    index = slot_index(mesh, slot_name)
    if index < 0:
        index = 0
    vertices = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, 0, index)[0]
    if not vertices:
        return None
    xs, ys, zs = [v.x for v in vertices], [v.y for v in vertices], [v.z for v in vertices]
    return (min(xs), min(ys), min(zs)), (max(xs), max(ys), max(zs))


def socket_names(mesh):
    component = unreal.StaticMeshComponent()
    component.set_static_mesh(mesh)
    return [str(name) for name in component.get_all_socket_names()]


def copy_sockets(default_mesh, zeiss_mesh):
    for name in socket_names(zeiss_mesh):
        zeiss_mesh.remove_socket(zeiss_mesh.find_socket(name))
    for name in socket_names(default_mesh):
        source = default_mesh.find_socket(name)
        socket = unreal.new_object(unreal.StaticMeshSocket, outer=zeiss_mesh)
        for prop in ("socket_name", "relative_location", "relative_rotation", "relative_scale", "tag"):
            socket.set_editor_property(prop, source.get_editor_property(prop))
        zeiss_mesh.add_socket(socket)
    log(f"{zeiss_mesh.get_name()} sockets {socket_names(zeiss_mesh)} (default {socket_names(default_mesh)})")


def assign_materials(gun, default_mesh, zeiss_mesh):
    weapon_material = default_mesh.get_editor_property("static_materials")[0].get_editor_property(
        "material_interface")
    wanted = {WEAPON_SLOT: weapon_material,
              OPTIC_SLOT: unreal.load_asset(f"{OPTICS_FOLDER}/MI_ZeissOptic_{gun}"),
              LENS_SLOT: unreal.load_asset(f"{OPTICS_FOLDER}/M_ZeissIRLens"),
              BEAM_SLOT: unreal.load_asset(f"{OPTICS_FOLDER}/M_ZeissIRBeam")}
    for slot_name, material in wanted.items():
        index = slot_index(zeiss_mesh, slot_name)
        if index < 0 or material is None:
            fail(f"{zeiss_mesh.get_name()} slot {slot_name} index={index} material={material}")
            continue
        zeiss_mesh.set_material(index, material)


def import_gun(gun, uniform_scale):
    spec = GUNS[gun]
    folder, name = spec["zeiss"].rsplit("/", 1)
    return import_file(f"{SOURCE_DIR}/{spec['fbx']}", folder, name, fbx_options(uniform_scale))


def check_gun_section(gun, default_mesh, zeiss_mesh):
    """The gun section must sit exactly where the default gun is; returns the size ratio (1 = right scale)."""
    default_low, default_high = section_bounds(default_mesh, "")
    zeiss_low, zeiss_high = section_bounds(zeiss_mesh, WEAPON_SLOT)
    ratio = (zeiss_high[0] - zeiss_low[0]) / (default_high[0] - default_low[0])
    log(f"{gun} gun section default={default_low}..{default_high} zeiss={zeiss_low}..{zeiss_high} ratio={ratio:.4f}")
    return ratio, default_low, default_high, zeiss_low, zeiss_high


def step_meshes():
    for gun, spec in GUNS.items():
        default_mesh = unreal.load_asset(spec["default"])
        zeiss_mesh = import_gun(gun, 1.0)
        if zeiss_mesh is None:
            fail(f"mesh import {gun}")
            continue
        ratio = check_gun_section(gun, default_mesh, zeiss_mesh)[0]
        if abs(ratio - 1.0) > 0.01:
            log(f"{gun} reimport with uniform scale {1.0 / ratio:.5f}")
            zeiss_mesh = import_gun(gun, 1.0 / ratio)
        ratio, d_low, d_high, z_low, z_high = check_gun_section(gun, default_mesh, zeiss_mesh)
        # The FG 42 lost its small scope (above the receiver); everything below must line up, Y included (handedness).
        off = max(abs(z_low[0] - d_low[0]), abs(z_high[0] - d_high[0]), abs(z_low[1] - d_low[1]),
                  abs(z_low[2] - d_low[2]))
        if abs(ratio - 1.0) > 0.01 or off > BOUNDS_TOLERANCE:
            fail(f"{gun} gun section does not line up with the default (ratio {ratio:.4f}, off {off:.2f} cm)")
        assign_materials(gun, default_mesh, zeiss_mesh)
        copy_sockets(default_mesh, zeiss_mesh)
        zeiss_mesh.set_editor_property("light_map_resolution", default_mesh.get_editor_property("light_map_resolution"))
        save(spec["zeiss"], zeiss_mesh.get_name())


# ---- gameplay assets --------------------------------------------------------------------------------------------------

def step_weapons():
    technology = enum_value(unreal.Technology, KIT_TECH)
    for gun, spec in GUNS.items():
        blueprint = unreal.load_asset(spec["weapon"])
        cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(blueprint))
        cdo.set_editor_property("field_kit_mesh_technology", technology)
        cdo.set_editor_property("field_kit_mesh", unreal.load_asset(spec["zeiss"]))
        blueprint.modify()
        unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
        cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(blueprint))
        mesh = cdo.get_editor_property("field_kit_mesh")
        log(f"{gun} weapon kit tech={cdo.get_editor_property('field_kit_mesh_technology')} "
            f"mesh={mesh.get_name() if mesh else None}")
        if cdo.get_editor_property("field_kit_mesh_technology") != technology or mesh is None:
            fail(f"{gun} weapon Blueprint did not keep the kit mesh")
            continue
        save(spec["weapon"], blueprint.get_name())


def step_effect():
    path = f"{EFFECT_FOLDER}/{EFFECT_NAME}"
    if ASSETS.does_asset_exist(path):
        blueprint = unreal.load_asset(path)
    else:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", unreal.TE_ZeissOpticsKit)
        blueprint = unreal.AssetToolsHelpers.get_asset_tools().create_asset(EFFECT_NAME, EFFECT_FOLDER, unreal.Blueprint,
                                                                            factory)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    save(path, EFFECT_NAME)
    cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(blueprint))
    if cdo.get_editor_property("Technology") != enum_value(unreal.Technology, KIT_TECH):
        fail(f"{EFFECT_NAME} technology is {cdo.get_editor_property('Technology')}")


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
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    library = unreal.SubobjectDataBlueprintFunctionLibrary
    result = []
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(blueprint):
        data = library.get_data(handle)
        template = library.get_object(data)
        if template is not None:
            result.append((str(library.get_variable_name(data)), template, bool(library.is_inherited_component(data))))
    return result


def add_component(blueprint, component_class, name):
    for variable_name, template, inherited in gather(blueprint):
        if not inherited and (variable_name == name or template.get_name().startswith(name)):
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


def used_slots(blueprint):
    """Slots the loft's other ability components ask for (any component with PreferredAbilityIndex settings)."""
    slots = set()
    for name, template, _ in gather(blueprint):
        if name.startswith(RESEARCH_COMPONENT):
            continue
        for prop in ("TechAbilitySettingsPerFaction", "PreferredAbilityIndex"):
            try:
                value = template.get_editor_property(prop)
            except Exception:  # noqa: BLE001 - most components have neither property
                continue
            if isinstance(value, int):
                slots.add(value)
                log(f"sniper loft {name} slot {value}")
            else:
                for settings in value.values():
                    slots.add(settings.get_editor_property("PreferredAbilityIndex"))
                log(f"sniper loft {name} research slots {[s.get_editor_property('PreferredAbilityIndex') for s in value.values()]}")
    return slots


def step_research():
    blueprint = unreal.load_asset(SNIPER_LOFT)
    taken = used_slots(blueprint)
    free = [slot for slot in PREFERRED_RESEARCH_SLOTS if slot not in taken]
    if not free:
        fail(f"sniper loft has no free slot among {PREFERRED_RESEARCH_SLOTS} (taken {sorted(taken)})")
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
        data.set_editor_property("required_building", enum_value(unreal.NomadicSubtype, REQUIRED_BUILDING))
        settings = unreal.ResearchTechnologyAbilitySettings()
        settings.set_editor_property("PreferredAbilityIndex", slot)
        settings.set_editor_property("TechnologyData", data)
        settings_map[getattr(unreal.RTSFaction, faction)] = settings
    template.set_editor_property("TechAbilitySettingsPerFaction", settings_map)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    log(f"sniper loft research slot {slot} factions {GERMAN_FACTIONS}")
    save(SNIPER_LOFT, "Ger_Bxp_BarracksSniperLoft")


def step_techmap():
    effect = f"{EFFECT_FOLDER}/{EFFECT_NAME}.{EFFECT_NAME}_C"
    command = f"RTS.TechSetup.AddMakeMapEntries {CONTROLLER} GetPlayerTechs {KIT_TECH}={effect}"
    unreal.SystemLibrary.execute_console_command(None, command)
    log("techmap command sent; see RTS_TECH_SETUP RESULT in the log")


def step_owners():
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    options = unreal.AssetRegistryDependencyOptions()
    for gun, spec in GUNS.items():
        package = spec["weapon"]
        referencers = registry.get_referencers(package, options) or []
        log(f"{gun} weapon used by {[str(r) for r in referencers]}")


STEPS = {"textures": step_textures, "materials": step_materials, "meshes": step_meshes, "weapons": step_weapons,
         "effect": step_effect, "icon": step_icon, "buttons": step_buttons, "research": step_research,
         "techmap": step_techmap, "owners": step_owners}
ORDER = ["textures", "materials", "meshes", "weapons", "effect", "icon", "buttons", "research", "techmap", "owners"]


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
