"""Builds the Roof Grenade Launcher field kit (Docs/Units/FieldKit_RoofGrenadeLauncher.md). Idempotent; run again
after a failure. Needs the C++ of 2026-12-03 (AEmbeddedGrenadeLauncherTurret, RoofGrenadeLauncher_30MM_Incendiary,
infantry-only targets on AEmbeddedInfantryTurret).

Steps (python setup_field_kit_roof_grenade.py [step ...], default all):
  gunner    Ger_EIT_RoofGrenadeLauncher: child of AEmbeddedGrenadeLauncherTurret with the MG 42 scavenger's soldier
            (mesh, materials, anim class) holding the infantry grenade rifle (SM_Ger_InfantryWeapon_GrenadeRifle);
            incendiary grenades with the 234/3 incendiary support gun's flame impacts and the mortar launch sound.
  sockets   KitGrenadeLauncher sockets (the gunner's feet) on the Puma turret collision meshes (roof hatch - 80) and
            the 234/3 hull meshes (rear deck)
  mounts    KitGrenadeLauncherMount (RequiredTechnology = the kit) on Puma, FlamePuma and 234/3 (variants inherit);
            the 234/3 open turrets are in TurretClassesWithoutMount, so its gunner stands on the hull
  effect    TEBP_Ger_FieldKitRoofGrenadeLauncher (child of UTE_EmbeddedGunnerKit): Technology + TanksToApplyTo
  icon      imports Source/Tools/FieldKits/icons/T_TechIcon_FieldKitRoofGrenadeLauncher.png (the owner's pick)
  buttons   research row (title, text, icon) in Buttons_DataTableb
  research  research slot 11 on the Light Steel Forge's Fuel Expansion, both German factions
  techmap   Tech_FieldKit_RoofGrenadeLauncher -> TEBP in RTS_BP_PlayerController GetPlayerTechs
Throwaway headless editor (not the shared one); run_setup_field_kit_roof_grenade.sh splits the steps into a run
without shared assets and one that holds Saved/AgentLocks/fieldkit_shared_assets.lockdir:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -nullrhi
    "-ExecCmds=py D:/UE5Projects/RTS_Survival/Source/Tools/FieldKits/setup_field_kit_roof_grenade.py <steps>"
    -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding
Grep FIELDKIT_SETUP in the log. A save fails while another editor holds the package (FIELDKIT_SETUP_FAIL).
"""
import json
import os
import sys
import traceback

import unreal

KIT_TECH = "Tech_FieldKit_RoofGrenadeLauncher"
GERMAN = "/Game/RTS_Survival/Blueprints/Turrets/EmbInfantryTurrets/German"
SOLDIER_SOURCE = GERMAN + "/Ger_EIT_MG42_Scavenger"
GUNNER = GERMAN + "/Ger_EIT_RoofGrenadeLauncher"
LAUNCHER_MESH = ("/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/German/GrenadeRifle/"
                 "SM_Ger_InfantryWeapon_GrenadeRifle")
VEH = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar"
# The 234/3 incendiary support gun: its FlameImpacts variable is the incendiary surface impact map.
INCENDIARY_TURRET = VEH + "/Sdkfz_234_3/IncendiarySupport/EmbTurret_Sdkfz_234_3_IncendiarySupport"
SFX = "/Game/RTS_Survival/ImpactSfxVfx/2MediumCalibre"
SOUND_SETTINGS = "/Game/RTS_Survival/Sounds/Settings/MediumCaliber"
VFX = {
    "LaunchSound": "/Game/RTS_Survival/Sounds/WeaponSounds/Artillery/Mortars/Cue_MortarLaunch",
    "BounceSound": SFX + "/Bounce/S_MediumCalibre_HEBounce",
    "BounceEffect": SFX + "/Bounce/NS_MediumCalibreBounce",
    "ImpactAttenuation": SOUND_SETTINGS + "/Att_MediumCaliber_WeaponImpact",
    "ImpactConcurrency": SOUND_SETTINGS + "/SC_MediumCaliber_Impact",
    "LaunchAttenuation": SOUND_SETTINGS + "/Att_MediumCaliber_Launch",
    "LaunchConcurrency": SOUND_SETTINGS + "/SC_MediumCaliber_Launch",
}
# A hand-held launcher: smaller muzzle and impacts than the 234/3's 50 mm flame charge (0.6 launch, 1.0 impact).
LAUNCH_SCALE = 0.4
IMPACT_SCALE = 0.6
# Low lob over 1-10 m: apex = distance * multiplier + offset (at least MinApexOffset above the higher end).
ARCH = {"ApexHeightMultiplier": 0.1, "ApexHeightOffset": 120.0, "MinApexOffset": 60.0}
SOCKET_NAME = "KitGrenadeLauncher"
TURRETS = "/Game/RTS_Survival/Blueprints/Turrets/German/Light/PumaTurrets"
# Socket = where the gunner's feet go (the mount adds no offset). Puma turret: the roof hatch behind the gun, hatch top
# - 80 (his upper body shows, like the MG 42 kit); 234/3: on the rear (engine) deck, behind the open fighting
# compartment, clear of the gun at any traverse. Heights from the meshes' vertices
# (Saved/FieldKits/RoofGrenade/hosts.json): Puma turret roofs z 56.3 (Flame Puma 59.4), 234/3 deck z 160
# (incendiary support: raised deck z 198) at x -200..-140.
SOCKETS = [
    (TURRETS + "/NewPuma/Meshes/SM_Collision_PumaTurret", (-35.0, 0.0, -24.0)),
    (TURRETS + "/DualBarrel/SM_Collision_Puma_DualBarrel_Turret", (-35.0, 0.0, -24.0)),
    (TURRETS + "/FlamePuma/Mesh/SM_Collision_FlamePumaTurret", (-35.0, 0.0, -21.0)),
    (TURRETS + "/RadixiteSniper/SM_Collision_Puma_RadixiteSniper_Turret", (-35.0, 0.0, -24.0)),
    (VEH + "/Sdkfz_234_3/Meshes/SM_Hull_Sdkfz_234_3", (-170.0, 0.0, 160.0)),
    (VEH + "/Sdkfz_234_3/StummelAssault/SM_Sdkfz234_3_StummelAssault_Hull", (-170.0, 0.0, 160.0)),
    (VEH + "/Sdkfz_234_3/IncendiarySupport/SM_Sdkfz234_3_IncendiarySupport_Hull", (-170.0, 0.0, 198.0)),
]
# Base vehicles; the Puma and 234/3 variants inherit the mount.
KIT_HOSTS = [
    VEH + "/Puma/Ger_ArmoredCar_Puma",
    VEH + "/Puma/Ger_ArmoredCar_FlamePuma",
    VEH + "/Sdkfz_234_3/Ger_ArmoredCar_Sdkfz_234_3",
]
TURRETS_WITHOUT_MOUNT = {
    VEH + "/Sdkfz_234_3/Ger_ArmoredCar_Sdkfz_234_3": [
        "EmbTurret_Sdkfz_234_3", "EmbTurret_Sdkfz_234_3_IncendiarySupport", "EmbTurret_Sdkfz_234_3_StummelAssault"],
}
KIT_MOUNT_NAME = "KitGrenadeLauncherMount"
# Tank_Sdkfz_232_3 is the 234/3 (the test's HOST lines log every host's subtype).
TANK_SUBTYPES = ["Tank_Puma", "Tank_FlamePuma", "Tank_Sdkfz_232_3"]
EFFECT_FOLDER = "/Game/RTS_Survival/Blueprints/TechTree/GerTechs/FieldKits"
EFFECT_NAME = "TEBP_Ger_FieldKitRoofGrenadeLauncher"
BUTTONS = "/Game/RTS_Survival/Blueprints/GameUI/ActionUI/Data/Buttons_DataTableb"
ICON = "/Game/RTS_Survival/Textures/GameUI/TechTree/GerTech/T_TechIcon_FieldKitRoofGrenadeLauncher"
PLACEHOLDER_ICON = "/Game/RTS_Survival/Textures/GameUI/TechTree/GerTech/T_TechIcon_InfantryKit"
RESEARCH_TITLE = "<Text_Title>Field Kit: Roof Grenade Launcher</>"
RESEARCH_TEXT = ("A grenadier with an incendiary grenade launcher rides on every Puma and Sd.Kfz. 234/3, variants "
                 "included: on the Puma's turret roof, on the 234/3's rear deck. He fires on his own at enemy "
                 "infantry within 10 m and sets the ground burning; he never fires at vehicles, buildings or "
                 "aircraft. \\n<Text_sExp>Field kit:</> fitted to vehicles already built and to every new one, for "
                 "this mission only")
FUEL_EXPANSION = ("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Forge/RadixFuel/"
                  "Ger_Bxp_LFactoryFuelExpansion")
RESEARCH_COMPONENT = "RoofGrenadeLauncherKitResearch"
# Slot 10 is the Radix Fuel Injection kit's (side-session note radix_fuel_injection.md).
RESEARCH_INDEX = 11
# Proposal (owner's economy rule: no rebalancing without their OK); same as the MG 42 hatch gunner kit.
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


def find_asset(name_or_path):
    if name_or_path.startswith("/"):
        return name_or_path
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    matches = [str(data.package_name) for data in registry.get_assets_by_path("/Game/RTS_Survival", recursive=True)
               if str(data.asset_name) == name_or_path]
    if len(matches) != 1:
        raise RuntimeError(f"{name_or_path}: {len(matches)} matches {matches}")
    return matches[0]


def generated_class(path):
    blueprint = unreal.load_asset(path)
    if blueprint is None:
        raise RuntimeError(f"{path} does not exist yet: run the own steps (gunner sockets effect) first")
    return unreal.BlueprintEditorLibrary.generated_class(blueprint)


def create_blueprint(path, parent_class):
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.load_asset(path)
    folder, name = path.rsplit("/", 1)
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", parent_class)
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.Blueprint, factory)


# ---------------------------------------------------------------------------------------------------------- gunner

def copy_properties(source, target, names):
    for name in names:
        target.set_editor_property(name, source.get_editor_property(name))


def get_muzzle_x(static_mesh):
    """X of the weapon's muzzle socket (L_0 or the MG's BulletLaunch0, else the socket farthest along X)."""
    sockets = static_mesh.get_sockets_by_tag("")
    for name in ("L_0", "BulletLaunch0"):
        socket = static_mesh.find_socket(name)
        if socket is not None:
            return socket.get_editor_property("relative_location").x
    if not sockets:
        return 0.0
    return max((socket.get_editor_property("relative_location").x for socket in sockets), key=abs)


def make_weapon_setup():
    weapon = unreal.InitWeaponStateArchProjectile()
    weapon.set_editor_property("WeaponName", "RoofGrenadeLauncher_30MM_Incendiary")
    weapon.set_editor_property("FireSocketName", "L_0")
    weapon.set_editor_property("WeaponBurstMode", unreal.WeaponFireMode.SINGLE)
    vfx = weapon.get_editor_property("WeaponVFX")
    for name, path in VFX.items():
        asset = unreal.load_asset(path)
        if asset is None:
            fail(f"gunner VFX {name} {path} not found")
            continue
        vfx.set_editor_property(name, asset)
    incendiary_cdo = unreal.get_default_object(generated_class(INCENDIARY_TURRET))
    impacts = incendiary_cdo.get_editor_property("FlameImpacts")
    if not impacts:
        fail("incendiary support turret FlameImpacts is empty")
    vfx.set_editor_property("SurfaceImpactEffects", impacts)
    vfx.set_editor_property("LaunchScale", unreal.Vector(LAUNCH_SCALE, LAUNCH_SCALE, LAUNCH_SCALE))
    vfx.set_editor_property("ImpactScale", unreal.Vector(IMPACT_SCALE, IMPACT_SCALE, IMPACT_SCALE))
    weapon.set_editor_property("WeaponVFX", vfx)
    arch = weapon.get_editor_property("ArchSettings")
    for name, value in ARCH.items():
        arch.set_editor_property(name, value)
    weapon.set_editor_property("ArchSettings", arch)
    return weapon, len(impacts)


def step_gunner():
    blueprint = create_blueprint(GUNNER, unreal.EmbeddedGrenadeLauncherTurret)
    # Compile first: CDO values set after the last compile are what gets saved.
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(blueprint))
    source = unreal.get_default_object(generated_class(SOLDIER_SOURCE))
    source_soldier = source.get_editor_property("SoldierMesh")
    soldier = cdo.get_editor_property("SoldierMesh")
    soldier.set_skeletal_mesh_asset(source_soldier.get_skeletal_mesh_asset())
    copy_properties(source_soldier, soldier, ["override_materials", "anim_class", "relative_location",
                                              "relative_rotation", "relative_scale3d"])
    weapon_mesh = cdo.get_editor_property("WeaponMesh")
    source_weapon_mesh = source.get_editor_property("WeaponMesh")
    launcher = unreal.load_asset(LAUNCHER_MESH)
    weapon_mesh.set_static_mesh(launcher)
    copy_properties(source_weapon_mesh, weapon_mesh, ["relative_location", "relative_rotation", "relative_scale3d"])
    # Same grip as the MG, but turned around when the two meshes point their muzzles along opposite X.
    source_muzzle_x = get_muzzle_x(source_weapon_mesh.static_mesh)
    launcher_muzzle_x = get_muzzle_x(launcher)
    log(f"gunner muzzle x: {source_weapon_mesh.static_mesh.get_name()} {source_muzzle_x}, launcher {launcher_muzzle_x}")
    if source_muzzle_x * launcher_muzzle_x < 0:
        rotation = weapon_mesh.get_editor_property("relative_rotation")
        weapon_mesh.set_editor_property("relative_rotation",
                                        unreal.Rotator(rotation.roll, rotation.pitch, rotation.yaw + 180.0))
    log(f"gunner weapon relative {weapon_mesh.get_editor_property('relative_location')} "
        f"{weapon_mesh.get_editor_property('relative_rotation')}")
    settings = source.get_editor_property("InfantryTurretSettings")
    settings.set_editor_property("bEngageInfantryOnly", True)
    settings.set_editor_property("bIgnoreHostAttackOrders", True)
    cdo.set_editor_property("InfantryTurretSettings", settings)
    weapon, impact_count = make_weapon_setup()
    cdo.set_editor_property("GrenadeWeapon", weapon)
    unreal.EditorAssetLibrary.save_loaded_asset(blueprint, only_if_is_dirty=False)
    log(f"gunner soldier {soldier.get_skeletal_mesh_asset().get_name()} anim {soldier.get_editor_property('anim_class')}"
        f" weapon {weapon_mesh.static_mesh.get_name()} impacts {impact_count}")
    save(GUNNER, "Ger_EIT_RoofGrenadeLauncher")


# --------------------------------------------------------------------------------------------------------- sockets

def step_sockets():
    for path, location in SOCKETS:
        mesh = unreal.load_asset(path)
        if mesh is None:
            fail(f"socket mesh {path} not found")
            continue
        socket = mesh.find_socket(SOCKET_NAME)
        if socket is None:
            socket = unreal.StaticMeshSocket(mesh)
            socket.set_editor_property("socket_name", SOCKET_NAME)
            mesh.add_socket(socket)
            socket = mesh.find_socket(SOCKET_NAME)
        socket.set_editor_property("relative_location", unreal.Vector(*location))
        socket.set_editor_property("relative_rotation", unreal.Rotator(0, 0, 0))
        mesh.modify()
        log(f"socket {SOCKET_NAME} {location} on {path}")
        save(path, mesh.get_name())


# ---------------------------------------------------------------------------------------------------------- mounts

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


def step_mounts():
    kit = enum_value(unreal.Technology, KIT_TECH)
    gunner_class = generated_class(GUNNER)
    for host in KIT_HOSTS:
        blueprint = unreal.load_asset(host)
        mount = add_component(blueprint, unreal.EmbeddedTurretMountComponent, KIT_MOUNT_NAME)
        if mount is None:
            continue
        mount.set_editor_property("EmbeddedTurretClasses", [gunner_class])
        mount.set_editor_property("MountMesh", unreal.EmbeddedTurretMountMesh.TANK_TURRET_THEN_HULL_MESH)
        mount.set_editor_property("MountSocketName", SOCKET_NAME)
        mount.set_editor_property("MountLocalOffset", unreal.Vector(0, 0, 0))
        mount.set_editor_property("RequiredTechnology", kit)
        mount.set_editor_property("TurretClassesWithoutMount",
                                  [generated_class(find_asset(name)) for name in TURRETS_WITHOUT_MOUNT.get(host, [])])
        unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
        log(f"{blueprint.get_name()} {KIT_MOUNT_NAME} socket {SOCKET_NAME} without "
            f"{TURRETS_WITHOUT_MOUNT.get(host, [])}")
        save(host, blueprint.get_name())


# ---------------------------------------------------------------------------------------------------------- effect

def step_effect():
    path = f"{EFFECT_FOLDER}/{EFFECT_NAME}"
    blueprint = create_blueprint(path, unreal.TE_EmbeddedGunnerKit)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(blueprint))
    # UTE_EmbeddedGunnerKit's constructor is the MG 42 kit's; this child is the grenade launcher kit.
    cdo.set_editor_property("Technology", enum_value(unreal.Technology, KIT_TECH))
    cdo.set_editor_property("TanksToApplyTo", [enum_value(unreal.TankSubtype, name) for name in TANK_SUBTYPES])
    unreal.EditorAssetLibrary.save_loaded_asset(blueprint, only_if_is_dirty=False)
    save(path, EFFECT_NAME)
    if cdo.get_editor_property("Technology") != enum_value(unreal.Technology, KIT_TECH):
        fail(f"{EFFECT_NAME} technology is {cdo.get_editor_property('Technology')}")
    log(f"{EFFECT_NAME} tanks {list(cdo.get_editor_property('TanksToApplyTo'))}")


# ------------------------------------------------------------------------------------------------------------ icon

def step_icon():
    png = os.path.join(os.path.dirname(os.path.abspath(__file__)), "icons", ICON.split("/")[-1] + ".png")
    if not os.path.exists(png):
        fail(f"icon {png} missing (render the options and pick one first)")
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


# --------------------------------------------------------------------------------------------------------- buttons

def text_value(text):
    return '"' + text.replace('"', "'") + '"'


def step_buttons():
    table = unreal.load_asset(BUTTONS)
    rows = json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))
    research = next(row for row in rows if row["Name"] == "IdResearchTechnology")
    icon = ICON if unreal.EditorAssetLibrary.does_asset_exist(ICON) else PLACEHOLDER_ICON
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


# -------------------------------------------------------------------------------------------------------- research

def get_research_slots(template):
    """Returns {faction: PreferredAbilityIndex} of one research component."""
    slots = {}
    for faction, settings in template.get_editor_property("TechAbilitySettingsPerFaction").items():
        slots[str(faction)] = settings.get_editor_property("PreferredAbilityIndex")
    return slots


def step_research():
    blueprint = unreal.load_asset(FUEL_EXPANSION)
    # The Fuel Expansion holds several field kits; only refuse a slot clash with another kit's research.
    for name, template, _ in gather(blueprint):
        if template.get_class().get_name() != "ResearchTechnologyAbilityComp" or name.startswith(RESEARCH_COMPONENT):
            continue
        slots = get_research_slots(template)
        log(f"fuel expansion research {name} slots {slots}")
        if RESEARCH_INDEX in slots.values():
            fail(f"fuel expansion research {name} already uses slot {RESEARCH_INDEX}")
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
    log(f"fuel expansion research components {research}")
    save(FUEL_EXPANSION, "Ger_Bxp_LFactoryFuelExpansion")


# --------------------------------------------------------------------------------------------------------- techmap

def step_techmap():
    effect = f"{EFFECT_FOLDER}/{EFFECT_NAME}.{EFFECT_NAME}_C"
    generated_class(f"{EFFECT_FOLDER}/{EFFECT_NAME}")  # Raises when the effect step has not run yet.
    command = f"RTS.TechSetup.AddMakeMapEntries {CONTROLLER} GetPlayerTechs {KIT_TECH}={effect}"
    unreal.SystemLibrary.execute_console_command(None, command)
    log("techmap command sent; see RTS_TECH_SETUP RESULT in the log")


STEPS = {"gunner": step_gunner, "sockets": step_sockets, "mounts": step_mounts, "effect": step_effect,
         "icon": step_icon, "buttons": step_buttons, "research": step_research, "techmap": step_techmap}
ORDER = ["gunner", "sockets", "mounts", "effect", "buttons", "research", "techmap"]


def main(arguments):
    arguments = [argument for argument in arguments if not argument.startswith("--")]
    selected = ORDER if not arguments or arguments[0] == "all" else arguments
    for step in selected:
        log(f"step {step}")
        try:
            STEPS[step]()
        except Exception:  # noqa: BLE001 - one failing step must not hide the others
            fail(f"step {step} raised {traceback.format_exc()}")
    log("RESULT " + ("PASS" if not FAILURES else "FAIL " + " | ".join(f[:300] for f in FAILURES)))


if __name__ == "__main__":
    try:
        main(sys.argv[1:])
    finally:
        if "--keep-open" not in sys.argv:
            unreal.SystemLibrary.quit_editor()
