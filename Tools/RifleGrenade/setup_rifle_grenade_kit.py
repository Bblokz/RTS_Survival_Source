"""Unreal side of the Schiessbecher rifle-grenade field kit (headless editor via run_rifle_grenade_editor.sh, with
"shared": it writes the Kar98 weapon, Buttons_DataTableb, the Sniper Loft and the player controller).

Steps (all by default, or name some): meshes, weapon, anim, effect, icon, buttons, research, techmap.
- meshes: imports Saved/RifleGrenade/final (build_rifle_grenade_meshes.py) as the cup-launcher Kar98k (default sockets
  copied, BulletLaunch0 moved to the cup mouth) and the two rifle grenades, all on the rifle's weapon material.
- weapon: Ger_Weapon_Kar98 shows the cup-launcher mesh once the kit is researched (every Kar98k of the player: the
  Jager-Trupp and Scavenger riflemen fire the volley; medics and Burrower Kumpel carry the cup without the card).
- anim: AN_RifleGrenade_HighAngleFire, the high-angle firing clip, blended from the standing rifle aim offsets.
- effect / icon / buttons / research / techmap: the kit's TEBP, research icon, research + volley cards, the research
  on the Sniper Loft (all German factions) and the controller tech map entry.
"""
import csv
import io
import json
import math
import os
import re
import sys
import traceback

import unreal

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/CrewEscape/Anims')
import ce_clip_tools as clip_tools  # noqa: E402 - frozen toolkit; only its sampling and blending helpers are used

KIT_TECH = "Tech_FieldKit_RifleGrenadeVolley"
GRENADE_TYPE_KEY = "15"
SOURCE_DIR = "D:/UE5Projects/RTS_Survival/Saved/RifleGrenade/final"
META = SOURCE_DIR + "/meta.json"
RIFLE_FOLDER = "/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/German/Kar98"
DEFAULT_RIFLE = RIFLE_FOLDER + "/Mesh/SM_Ger_InfWeapon_Kar"
KIT_RIFLE = RIFLE_FOLDER + "/Mesh/SM_Ger_InfWeapon_Kar_Schiessbecher"
WEAPON_NAME = "Ger_Weapon_Kar98"
GRENADE_FOLDER = "/Game/RTS_Survival/Meshes/Weapons/Grenades/RifleGrenade"
GRENADES = ("SM_Ger_GewehrSprengGranate", "SM_Ger_GewehrPanzerGranate")
# The grenades fly free at world scale; drawn 1.6x their real 20 cm so they read from the RTS camera.
GRENADE_IMPORT_SCALE = 1.6
MUZZLE_SOCKET = "BulletLaunch0"

ANIM_FOLDER = "/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/RifleGrenade"
ANIM_NAME = "AN_RifleGrenade_HighAngleFire"
ANIMS = "/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/"
ANIM_TEMPLATE = ANIMS + "Idle/Idle_Rifle_Hip"
AIM_CENTRE = ANIMS + "AO_Rifle_Standing/AO_Rifle_Centre"
AIM_UP = ANIMS + "AO_Rifle_Standing/AO_Rifle_Up"
SCRATCH = ANIM_FOLDER + "/Scratch"
# AO_Rifle_Up holds the rifle about vertical, the centre pose level: this blend raises it about 55 degrees.
AIM_BLEND = 0.61
RECOIL_BLEND = 0.74
# Seconds: raise, aim, fire at 1.0 (RifleGrenadeSettings::FireSecondsIntoClip), recoil, settle, hold, lower to 2.3.
CLIP_TIMELINE = ((0.0, 0.0), (0.6, AIM_BLEND), (1.0, AIM_BLEND), (1.07, RECOIL_BLEND), (1.4, AIM_BLEND),
                 (1.7, AIM_BLEND), (2.3, 0.0))

EFFECT_FOLDER = "/Game/RTS_Survival/Blueprints/TechTree/GerTechs/FieldKits"
EFFECT_NAME = "TEBP_Ger_FieldKitRifleGrenade"
BUTTONS = "/Game/RTS_Survival/Blueprints/GameUI/ActionUI/Data/Buttons_DataTableb"
ICON = "/Game/RTS_Survival/Textures/GameUI/TechTree/GerTech/T_TechIcon_FieldKitRifleGrenade"
ICON_PNG = "D:/UE5Projects/RTS_Survival/Source/Tools/FieldKits/icons/T_TechIcon_FieldKitRifleGrenade.png"
PLACEHOLDER_ICON = "/Game/RTS_Survival/Textures/GameUI/TechTree/GerTech/T_TechIcon_InfantryKit"
RESEARCH_TITLE = "Field Kit: Schiessbecher Rifle Grenades"
RESEARCH_TEXT = ("Kar98k riflemen of the Jager-Trupp and the Scavengers clamp a Schiessbecher cup launcher on their rifles and gain the "
                 "Rifle-Grenade Volley: high-angle grenades that drop over walls onto the defenders behind them. "
                 "Field kit: fits the rifles already in the field and every new one, for this mission only.")
VOLLEY_TITLE = "Rifle-Grenade Volley"
VOLLEY_TEXT = ("Choose a location. Every rifleman raises his Kar98k and lobs a Schiessbecher grenade in a high arc, "
               "over walls and onto defenders behind them. Aimed at an enemy vehicle they fire shaped charges.")
SNIPER_LOFT = ("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Barracks/SniperLoft/"
               "Ger_Bxp_BarracksSniperLoft")
RESEARCH_COMPONENT = "RifleGrenadeKitResearch"
PREFERRED_RESEARCH_SLOTS = (10, 11, 9, 8, 7, 6, 5)
# Proposal: the other kits' price, until the owner sets this kit's.
RESEARCH_COSTS = {"Resource_Radixite": 900, "Resource_VehicleParts": 250}
GERMAN_FACTIONS = ("GER_BREAKTHROUGH_DOCTRINE", "GER_STRIKE_DIVISION", "GER_ITALIAN_FACTION")
CONTROLLER = "/Game/RTS_Survival/Blueprints/Player/RTS_BP_PlayerController"

FAILURES = []
ASSETS = unreal.EditorAssetLibrary


def log(message):
    unreal.log("RIFLE_GRENADE_SETUP " + message)


def fail(message):
    FAILURES.append(message)
    unreal.log_error("RIFLE_GRENADE_SETUP_FAIL " + message)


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


def mesh_bounds(mesh):
    box = mesh.get_bounding_box()
    return box.min, box.max


def socket_names(mesh):
    component = unreal.StaticMeshComponent()
    component.set_static_mesh(mesh)
    return [str(name) for name in component.get_all_socket_names()]


def copy_sockets(default_mesh, kit_mesh, mouth_x):
    for name in socket_names(kit_mesh):
        kit_mesh.remove_socket(kit_mesh.find_socket(name))
    for name in socket_names(default_mesh):
        source = default_mesh.find_socket(name)
        socket = unreal.new_object(unreal.StaticMeshSocket, outer=kit_mesh)
        for prop in ("socket_name", "relative_location", "relative_rotation", "relative_scale", "tag"):
            socket.set_editor_property(prop, source.get_editor_property(prop))
        if name == MUZZLE_SOCKET:
            location = source.get_editor_property("relative_location")
            socket.set_editor_property("relative_location", unreal.Vector(mouth_x, location.y, location.z))
        kit_mesh.add_socket(socket)
    moved = kit_mesh.find_socket(MUZZLE_SOCKET)
    log(f"{kit_mesh.get_name()} sockets {socket_names(kit_mesh)} muzzle at "
        f"{moved.get_editor_property('relative_location') if moved else None}")


def weapon_material():
    default_mesh = unreal.load_asset(DEFAULT_RIFLE)
    return default_mesh.get_editor_property("static_materials")[0].get_editor_property("material_interface")


def step_meshes():
    with open(META) as handle:
        everything = json.load(handle)
    meta = everything["rifle"]
    default_mesh = unreal.load_asset(DEFAULT_RIFLE)
    folder, name = KIT_RIFLE.rsplit("/", 1)
    default_low, default_high = mesh_bounds(default_mesh)
    # The stock end of the kit rifle is the default's: import once, measure, and reimport at the scale that fits.
    kit_mesh = import_file(f"{SOURCE_DIR}/{name}.fbx", folder, name, fbx_options(1.0))
    ratio = mesh_bounds(kit_mesh)[0].x / default_low.x if kit_mesh else 0.0
    if kit_mesh is not None and abs(ratio - 1.0) > 0.01:
        log(f"rifle reimport with uniform scale {1.0 / ratio:.5f}")
        kit_mesh = import_file(f"{SOURCE_DIR}/{name}.fbx", folder, name, fbx_options(1.0 / ratio))
    if kit_mesh is None:
        fail("rifle mesh import")
        return
    kit_low, kit_high = mesh_bounds(kit_mesh)
    log(f"rifle bounds default {default_low}..{default_high} kit {kit_low}..{kit_high}")
    # The cup only adds length at the muzzle: the stock end and the height must line up with the default rifle.
    if abs(kit_low.x - default_low.x) > 0.2 or abs(kit_low.z - default_low.z) > 0.2:
        fail(f"kit rifle does not line up with the default (min {kit_low} vs {default_low})")
    kit_mesh.set_material(0, weapon_material())
    mouth_x = meta["muzzle_tip_units"] + meta["cup_mouth_beyond_muzzle_units"]
    copy_sockets(default_mesh, kit_mesh, mouth_x)
    kit_mesh.set_editor_property("light_map_resolution", default_mesh.get_editor_property("light_map_resolution"))
    save(KIT_RIFLE, name)
    for grenade_name in GRENADES:
        grenade = import_file(f"{SOURCE_DIR}/{grenade_name}.fbx", GRENADE_FOLDER, grenade_name, fbx_options(1.0))
        if grenade is None:
            fail(f"{grenade_name} import")
            continue
        low, high = mesh_bounds(grenade)
        wanted = everything[grenade_name]["length_cm"] * GRENADE_IMPORT_SCALE
        scale = wanted / (high.x - low.x)
        if abs(scale - 1.0) > 0.01:
            grenade = import_file(f"{SOURCE_DIR}/{grenade_name}.fbx", GRENADE_FOLDER, grenade_name, fbx_options(scale))
        grenade.set_material(0, weapon_material())
        low, high = mesh_bounds(grenade)
        log(f"{grenade_name} bounds {low}..{high}")
        save(f"{GRENADE_FOLDER}/{grenade_name}", grenade_name)


def find_weapon_blueprint():
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    for asset in registry.get_assets_by_path(RIFLE_FOLDER, recursive=True):
        if str(asset.asset_name) == WEAPON_NAME:
            return f"{asset.package_name}"
    return None


def step_weapon():
    path = find_weapon_blueprint()
    if path is None:
        fail(f"{WEAPON_NAME} not found under {RIFLE_FOLDER}")
        return
    technology = enum_value(unreal.Technology, KIT_TECH)
    blueprint = unreal.load_asset(path)
    cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(blueprint))
    current = cdo.get_editor_property("field_kit_mesh_technology")
    if current != enum_value(unreal.Technology, "TECH_NONE") and current != technology:
        fail(f"{WEAPON_NAME} already shows the kit mesh of {current}")
        return
    cdo.set_editor_property("field_kit_mesh_technology", technology)
    cdo.set_editor_property("field_kit_mesh", unreal.load_asset(KIT_RIFLE))
    blueprint.modify()
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(blueprint))
    mesh = cdo.get_editor_property("field_kit_mesh")
    log(f"{WEAPON_NAME} ({path}) kit tech={cdo.get_editor_property('field_kit_mesh_technology')} "
        f"mesh={mesh.get_name() if mesh else None}")
    if cdo.get_editor_property("field_kit_mesh_technology") != technology or mesh is None:
        fail(f"{WEAPON_NAME} did not keep the kit mesh")
        return
    save(path, WEAPON_NAME)


def full_pose(source, label):
    copy = f"{SCRATCH}/{label}"
    if ASSETS.does_asset_exist(copy):
        ASSETS.delete_asset(copy)
    if not ASSETS.duplicate_asset(source, copy):
        raise RuntimeError("duplicate " + source)
    anim = unreal.load_asset(copy)
    anim.set_editor_property("additive_anim_type", unreal.AdditiveAnimationType.AAT_NONE)
    return clip_tools.local_key(anim, 0.0)


def blend_keys(centre, up, weight):
    return {bone: clip_tools._blend(centre[bone], up[bone], weight) for bone in centre}


def clip_weights():
    """One blend weight per 30 fps frame along CLIP_TIMELINE, eased between the timeline points."""
    length = CLIP_TIMELINE[-1][0]
    frames = int(round(length * clip_tools.FPS))
    weights = []
    for frame in range(frames + 1):
        t = frame / clip_tools.FPS
        for (t0, w0), (t1, w1) in zip(CLIP_TIMELINE, CLIP_TIMELINE[1:]):
            if t0 <= t <= t1 + 1e-6:
                alpha = 0.0 if t1 <= t0 else (t - t0) / (t1 - t0)
                weights.append(w0 + (w1 - w0) * clip_tools._smooth(alpha))
                break
    return weights


def write_clip(keys):
    path = f"{ANIM_FOLDER}/{ANIM_NAME}"
    # Once the C++ loads the clip (URifleGrenadeComponent), it cannot be deleted: rewrite its tracks in place.
    if not ASSETS.does_asset_exist(path) and not ASSETS.duplicate_asset(ANIM_TEMPLATE, path):
        raise RuntimeError("duplicate failed " + path)
    anim = unreal.load_asset(path)
    controller = anim.get_editor_property("controller")
    frames = len(keys) - 1
    controller.open_bracket(unreal.Text("Write rifle grenade clip"), False)
    controller.set_frame_rate(unreal.FrameRate(clip_tools.FPS, 1), False)
    controller.set_number_of_frames(unreal.FrameNumber(frames), False)
    controller.remove_all_bone_tracks(False)
    try:
        controller.remove_all_curves_of_type(unreal.RawCurveTrackTypes.RCT_FLOAT, False)
    except Exception:  # noqa: BLE001 - older API name; the template's curves are harmless
        log("template curves kept")
    for bone in keys[0]:
        controller.add_bone_curve(bone, False)
        controller.set_bone_track_keys(bone, [k[bone].translation for k in keys], [k[bone].rotation for k in keys],
                                       [k[bone].scale3d for k in keys], False)
    controller.close_bracket(False)
    anim.set_editor_property("enable_root_motion", False)
    anim.set_editor_property("force_root_lock", False)
    try:
        unreal.AnimationLibrary.remove_all_animation_notify_tracks(anim)
    except Exception:  # noqa: BLE001
        log("notify tracks kept")
    ASSETS.save_loaded_asset(anim, only_if_is_dirty=False)
    return anim


def step_anim():
    centre = full_pose(AIM_CENTRE, "Centre")
    up = full_pose(AIM_UP, "Up")
    keys = [blend_keys(centre, up, weight) for weight in clip_weights()]
    anim = write_clip(keys)
    ASSETS.delete_directory(SCRATCH)
    length = anim.get_play_length()
    pose = clip_tools.pose_at(anim, 1.0)
    hand_r = unreal.AnimPoseExtensions.get_bone_pose(pose, "hand_r", unreal.AnimPoseSpaces.WORLD)
    muzzle = -hand_r.rotation.get_axis_x()
    log(f"{ANIM_NAME} length={length:.3f} frames={len(keys) - 1} rifle axis at fire {muzzle} "
        f"pitch~{math.degrees(math.asin(max(-1.0, min(1.0, muzzle.z)))):.1f}")
    if abs(length - CLIP_TIMELINE[-1][0]) > 0.05:
        fail(f"{ANIM_NAME} length {length}")


def step_effect():
    path = f"{EFFECT_FOLDER}/{EFFECT_NAME}"
    if ASSETS.does_asset_exist(path):
        blueprint = unreal.load_asset(path)
    else:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", unreal.TE_RifleGrenadeKit)
        blueprint = unreal.AssetToolsHelpers.get_asset_tools().create_asset(EFFECT_NAME, EFFECT_FOLDER, unreal.Blueprint,
                                                                            factory)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    save(path, EFFECT_NAME)
    cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(blueprint))
    if cdo.get_editor_property("Technology") != enum_value(unreal.Technology, KIT_TECH):
        fail(f"{EFFECT_NAME} technology is {cdo.get_editor_property('Technology')}")


def step_icon():
    if not os.path.exists(ICON_PNG):
        log(f"icon {ICON_PNG} not composed yet; the buttons keep the placeholder")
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


def card_entry(namespace, row_name, title, text, icon):
    icon_name = icon.split("/")[-1]
    return (f'(CustomTitle=NSLOCTEXT("{namespace}", "{row_name}Title", "<Text_Title>{title}</>"),'
            f'CustomDescription=NSLOCTEXT("{namespace}", "{row_name}Description", "{text}"),'
            f'CustomIcon="/Script/Engine.Texture2D\'{icon}.{icon_name}\'")')


CANCEL_TITLE = "Cancel Rifle-Grenade Volley"
CANCEL_TEXT = "Stops the riflemen from moving into range. No grenades are fired."
# Cancel cards share one icon per look; the flashbang's cancel card (key 13) lends its icon to this one.
CANCEL_ICON_DONOR_KEY = "13"


def cancel_icon(index, fallback):
    donor = str(index.get("IdCancelThrowGrenade", {}).get("CustomTypeMapping", {}).get(CANCEL_ICON_DONOR_KEY, ""))
    match = re.search(r"CustomIcon=\"/Script/Engine\.Texture2D'([^'.]+)\.", donor)
    return match.group(1) if match else fallback


def step_buttons():
    """Adds the research card (key = tech value), the volley card and its cancel card (key 15) through a CSV round trip,
    which keeps every other row's localized strings as they are; refuses an occupied key of another card."""
    table = unreal.load_asset(BUTTONS)
    library = unreal.DataTableFunctionLibrary
    icon = ICON if ASSETS.does_asset_exist(ICON) else PLACEHOLDER_ICON
    research_key = str(int(enum_value(unreal.Technology, KIT_TECH).value))
    if str(unreal.GrenadeAbilityType.RIFLE_GRENADE_VOLLEY.value) != GRENADE_TYPE_KEY:
        fail(f"RifleGrenadeVolley is {unreal.GrenadeAbilityType.RIFLE_GRENADE_VOLLEY.value}, not {GRENADE_TYPE_KEY}")
        return
    cards = {"IdResearchTechnology": (research_key, card_entry("RifleGrenadeKit", "Research", RESEARCH_TITLE,
                                                               RESEARCH_TEXT, icon), RESEARCH_TITLE),
             "IdThrowGrenade": (GRENADE_TYPE_KEY, card_entry("RifleGrenadeKit", "Volley", VOLLEY_TITLE, VOLLEY_TEXT,
                                                             icon), VOLLEY_TITLE)}
    before = json.loads(library.export_data_table_to_json_string(table))
    index = {row["Name"]: row for row in before}
    cards["IdCancelThrowGrenade"] = (GRENADE_TYPE_KEY, card_entry("RifleGrenadeKit", "CancelVolley", CANCEL_TITLE,
                                                                  CANCEL_TEXT, cancel_icon(index, icon)), CANCEL_TITLE)
    csv.field_size_limit(10000000)
    data = list(csv.reader(io.StringIO(library.export_data_table_to_csv_string(table))))
    column = data[0].index("CustomTypeMapping")
    changed = 0
    for row in data[1:]:
        if row[0] not in cards:
            continue
        key, entry, title = cards[row[0]]
        existing = index[row[0]]["CustomTypeMapping"].get(key)
        if existing is not None:
            if title not in str(existing):
                fail(f"{row[0]} key {key} belongs to another card: {str(existing)[:120]}")
            continue
        row[column] = row[column][:-1] + f",({key}, {entry}))"
        changed += 1
    if changed:
        buffer = io.StringIO()
        csv.writer(buffer).writerows(data)
        library.fill_data_table_from_csv_string(table, buffer.getvalue())
    after = json.loads(library.export_data_table_to_json_string(table))
    if len(after) != len(before):
        fail(f"Buttons_DataTableb rows {len(before)} -> {len(after)}; not saved")
        return
    for row in after:
        if row["Name"] in cards:
            key, _, title = cards[row["Name"]]
            value = str(row["CustomTypeMapping"].get(key))
            log(f"{row['Name']} key {key}: {value[:160]}")
            if title not in value:
                fail(f"{row['Name']} key {key} readback")
                return
    unchanged = sum(1 for old, new in zip(before, after) if old["Name"] not in cards and old == new)
    log(f"buttons: {changed} cards added, {unchanged}/{len(before) - len(cards)} other rows identical")
    if changed:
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
            else:
                for settings in value.values():
                    slots.add(settings.get_editor_property("PreferredAbilityIndex"))
            log(f"sniper loft {name} uses {prop}")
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
        settings = unreal.ResearchTechnologyAbilitySettings()
        settings.set_editor_property("PreferredAbilityIndex", slot)
        settings.set_editor_property("TechnologyData", data)
        settings_map[getattr(unreal.RTSFaction, faction)] = settings
    template.set_editor_property("TechAbilitySettingsPerFaction", settings_map)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    log(f"sniper loft research slot {slot} (taken {sorted(taken)}) factions {GERMAN_FACTIONS}")
    save(SNIPER_LOFT, "Ger_Bxp_BarracksSniperLoft")


def step_techmap():
    effect = f"{EFFECT_FOLDER}/{EFFECT_NAME}.{EFFECT_NAME}_C"
    command = f"RTS.TechSetup.AddMakeMapEntries {CONTROLLER} GetPlayerTechs {KIT_TECH}={effect}"
    unreal.SystemLibrary.execute_console_command(None, command)
    log("techmap command sent; see RTS_TECH_SETUP RESULT in the log")


STEPS = {"meshes": step_meshes, "weapon": step_weapon, "anim": step_anim, "effect": step_effect, "icon": step_icon,
         "buttons": step_buttons, "research": step_research, "techmap": step_techmap}
ORDER = ["meshes", "weapon", "anim", "effect", "icon", "buttons", "research", "techmap"]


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
