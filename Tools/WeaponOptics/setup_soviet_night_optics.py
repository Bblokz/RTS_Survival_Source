"""Set up Soviet night optics in a headless DebugGame editor. See Docs/Units/SovietNightOptics.md.
Run run_setup_soviet_night_optics.sh [textures materials meshes weapons]. Each step can be repeated.
"""
import math
import os
import sys
import traceback

import unreal

LAMP_COLOUR = unreal.LinearColor(0.10, 1.0, 0.22, 1.0)
LAMP_INTENSITY = 4.0
BEAM_INTENSITY = 0.25
BOUNDS_TOLERANCE = 1.0  # cm
SCALE_TOLERANCE = 0.01
SOURCE_DIR = "D:/UE5Projects/RTS_Survival/Saved/ClaudeExports/WeaponOptics/final_soviet"
WEAPONS_ROOT = "/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons"
ZEISS_FOLDER = WEAPONS_ROOT + "/German/ZeissOptics"
RUSSIAN = WEAPONS_ROOT + "/Russian"
OPTICS_FOLDER = RUSSIAN + "/NightOptics"


def gun_spec(folder, mesh, weapon):
    default = f"{RUSSIAN}/{folder}/{mesh}"
    return {"default": default, "night": default + "_Night", "weapon": f"{RUSSIAN}/{folder}/{weapon}"}


GUNS = {
    "Fedorov": gun_spec("Fedrov", "SM_Rus_InfWeapon_Fedrov_Avotmat", "Rus_Weapon_Fedrov"),
    "SVT40": gun_spec("SVT", "SM_Rus_InfWeapon_SVT-40", "Rus_Weapon_SVT"),
    "MosinSniper": gun_spec("Mosin", "SM_InfWeapon_MosinScope", "Rus_Weapon_MosinSniper"),
}
WEAPON_SLOT = "WeaponAtlas"
OPTIC_SLOT = "ZeissOptic"
LENS_SLOT = "ZeissIRLens"
BEAM_SLOT = "ZeissIRBeam"

FAILURES = []
MEL = unreal.MaterialEditingLibrary
ASSETS = unreal.EditorAssetLibrary


def log(message):
    unreal.log("SOVIET_NIGHT_SETUP " + message)


def fail(message):
    FAILURES.append(message)
    unreal.log_error("SOVIET_NIGHT_SETUP_FAIL " + message)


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
    if not os.path.isfile(filename):
        raise FileNotFoundError(filename)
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
    if not task.get_objects():
        raise RuntimeError(f"import failed: {filename}")
    return required_asset(f"{folder}/{name}")


# ---- textures ---------------------------------------------------------------------------------------------------------

def step_textures():
    for gun in GUNS:
        for suffix, srgb in (("BaseColor", True), ("ORM", False)):
            name = f"T_SovietNightOptic_{gun}_{suffix}"
            texture = import_file(f"{SOURCE_DIR}/{name}.png", OPTICS_FOLDER, name)
            texture.set_editor_property("srgb", srgb)
            if not srgb:
                texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
            save(f"{OPTICS_FOLDER}/{name}", name)


# ---- materials --------------------------------------------------------------------------------------------------------

def required_asset(path):
    asset = unreal.load_asset(path)
    if asset is None:
        raise RuntimeError(f"missing asset {path}")
    return asset


def material_instance(name, parent):
    path = f"{OPTICS_FOLDER}/{name}"
    if ASSETS.does_asset_exist(path):
        instance = required_asset(path)
    else:
        instance = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, OPTICS_FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(instance, required_asset(f"{ZEISS_FOLDER}/{parent}"))
    return instance


def step_materials():
    for gun in GUNS:
        name = f"MI_SovietNightOptic_{gun}"
        instance = material_instance(name, "M_ZeissOptic")
        for parameter in ("BaseColor", "ORM"):
            texture = required_asset(f"{OPTICS_FOLDER}/T_SovietNightOptic_{gun}_{parameter}")
            # UE 5.5's texture setter returns false even on success. Check the stored value instead.
            MEL.set_material_instance_texture_parameter_value(instance, parameter, texture)
            if MEL.get_material_instance_texture_parameter_value(instance, parameter) != texture:
                raise RuntimeError(f"{name} could not set {parameter}")
        save(f"{OPTICS_FOLDER}/{name}", name)

    # Blender writes V=0 at the lens. FBX flips it to V=1 there, as M_ZeissIRBeam expects.
    for part, parameter, intensity in (("Lens", "LampIntensity", LAMP_INTENSITY),
                                       ("Beam", "BeamIntensity", BEAM_INTENSITY)):
        name = f"MI_SovietNight{part}"
        instance = material_instance(name, f"M_ZeissIR{part}")
        MEL.set_material_instance_vector_parameter_value(instance, "LampColor", LAMP_COLOUR)
        MEL.set_material_instance_scalar_parameter_value(instance, parameter, intensity)
        if MEL.get_material_instance_vector_parameter_value(instance, "LampColor") != LAMP_COLOUR:
            raise RuntimeError(f"{name} could not set LampColor")
        if not math.isclose(MEL.get_material_instance_scalar_parameter_value(instance, parameter), intensity,
                            rel_tol=1e-6):
            raise RuntimeError(f"{name} could not set {parameter}")
        save(f"{OPTICS_FOLDER}/{name}", name)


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


def copy_sockets(default_mesh, night_mesh):
    for name in socket_names(night_mesh):
        night_mesh.remove_socket(night_mesh.find_socket(name))
    for name in socket_names(default_mesh):
        source = default_mesh.find_socket(name)
        socket = unreal.new_object(unreal.StaticMeshSocket, outer=night_mesh)
        for prop in ("socket_name", "relative_location", "relative_rotation", "relative_scale", "tag"):
            socket.set_editor_property(prop, source.get_editor_property(prop))
        night_mesh.add_socket(socket)
    log(f"{night_mesh.get_name()} sockets {socket_names(night_mesh)} (default {socket_names(default_mesh)})")


def assign_materials(gun, default_mesh, night_mesh):
    slots = [str(slot.get_editor_property("material_slot_name"))
             for slot in night_mesh.get_editor_property("static_materials")]
    if slots != [WEAPON_SLOT, OPTIC_SLOT, LENS_SLOT, BEAM_SLOT]:
        raise RuntimeError(f"{gun} unexpected FBX slots {slots}")
    atlas = default_mesh.get_editor_property("static_materials")[0].get_editor_property("material_interface")
    if atlas is None:
        raise RuntimeError(f"{gun} missing default weapon material")
    night_mesh.set_material(0, atlas)
    for index, name in enumerate((f"MI_SovietNightOptic_{gun}", "MI_SovietNightLens", "MI_SovietNightBeam"), 1):
        night_mesh.set_material(index, required_asset(f"{OPTICS_FOLDER}/{name}"))


def import_gun(gun, uniform_scale):
    spec = GUNS[gun]
    folder, name = spec["night"].rsplit("/", 1)
    return import_file(f"{SOURCE_DIR}/{name}.fbx", folder, name, fbx_options(uniform_scale))


def check_gun_section(gun, default_mesh, night_mesh):
    """The gun section must sit exactly where the default gun is; returns the size ratio (1 = right scale)."""
    default_low, default_high = section_bounds(default_mesh, "")
    night_low, night_high = section_bounds(night_mesh, WEAPON_SLOT)
    ratio = (night_high[0] - night_low[0]) / (default_high[0] - default_low[0])
    log(f"{gun} gun section default={default_low}..{default_high} night={night_low}..{night_high} ratio={ratio:.4f}")
    return ratio, default_low, default_high, night_low, night_high


def step_meshes():
    for gun, spec in GUNS.items():
        default_mesh = required_asset(spec["default"])
        night_mesh = import_gun(gun, 1.0)
        ratio = check_gun_section(gun, default_mesh, night_mesh)[0]
        if abs(ratio - 1.0) > SCALE_TOLERANCE:
            log(f"{gun} reimport with uniform scale {1.0 / ratio:.5f}")
            night_mesh = import_gun(gun, 1.0 / ratio)
        ratio, d_low, d_high, z_low, z_high = check_gun_section(gun, default_mesh, night_mesh)
        # Allow a replaced scope above the receiver. Check both X ends, bottom Z and handedness: a mirrored gun moves
        # both Y sides, a stripped side-mounted scope (the Mosin's PU) only one, so the closer Y side must match.
        side_off = min(abs(z_low[1] - d_low[1]), abs(z_high[1] - d_high[1]))
        off = max(abs(z_low[0] - d_low[0]), abs(z_high[0] - d_high[0]), side_off, abs(z_low[2] - d_low[2]))
        if abs(ratio - 1.0) > SCALE_TOLERANCE or off > BOUNDS_TOLERANCE:
            fail(f"{gun} gun section does not line up with the default (ratio {ratio:.4f}, off {off:.2f} cm)")
            continue
        assign_materials(gun, default_mesh, night_mesh)
        copy_sockets(default_mesh, night_mesh)
        night_mesh.set_editor_property("light_map_resolution", default_mesh.get_editor_property("light_map_resolution"))
        save(spec["night"], night_mesh.get_name())


# ---- gameplay assets --------------------------------------------------------------------------------------------------

def step_weapons():
    unlock = unreal.FieldKitMeshUnlock.OWNER_RESEARCH_CENTER
    technology = enum_value(unreal.Technology, "Tech_NONE")
    for gun, spec in GUNS.items():
        blueprint = required_asset(spec["weapon"])
        night_mesh = required_asset(spec["night"])
        blueprint.modify()
        cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(blueprint))
        cdo.set_editor_property("field_kit_mesh", night_mesh)
        cdo.set_editor_property("field_kit_mesh_unlock", unlock)
        cdo.set_editor_property("field_kit_mesh_technology", technology)
        unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
        cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(blueprint))
        mesh = cdo.get_editor_property("field_kit_mesh")
        mode = cdo.get_editor_property("field_kit_mesh_unlock")
        tech = cdo.get_editor_property("field_kit_mesh_technology")
        log(f"{gun} {blueprint.get_name()} unlock={mode} tech={tech} mesh={mesh.get_name() if mesh else None}")
        if mesh != night_mesh or mode != unlock or tech != technology:
            fail(f"{gun} weapon Blueprint did not keep its settings")
            continue
        save(spec["weapon"], blueprint.get_name())


STEPS = {"textures": step_textures, "materials": step_materials, "meshes": step_meshes, "weapons": step_weapons}


def main(arguments):
    selected = [argument for argument in arguments if argument != "--keep-open"] or list(STEPS)
    for step in selected:
        log(f"step {step}")
        try:
            STEPS[step]()
        except Exception:
            fail(f"step {step} raised {traceback.format_exc()}")
        if FAILURES:
            break
    log("RESULT " + ("PASS" if not FAILURES else "FAIL " + " | ".join(f[:300] for f in FAILURES)))


try:
    main(sys.argv[1:])
finally:
    if "--keep-open" not in sys.argv:
        unreal.SystemLibrary.quit_editor()
