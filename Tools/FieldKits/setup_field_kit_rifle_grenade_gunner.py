"""Unreal Python authoring for the Rifle-Grenade Gunner field kit (owner's pick 2026-12-15: phase 1 on the StuG III,
Marder, Panzerjager I and Wespe). Docs: Source/Docs/Units/FieldKit_RifleGrenadeGunner.md.

A Jager-Trupp rifleman with the Schiessbecher Kar98k rides on each host and lobs 30 mm rifle grenades at enemy infantry
on his own (AEmbeddedGrenadeLauncherTurret with HighAngleAimPitch: he holds the rifle raised while engaging). Reuses
setup_field_kit_roof_grenade.py's helpers with this kit's names.

Runs in a throwaway editor (not the shared one), one step list per run:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -nullrhi -unattended -nosplash
    -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding
    "-ExecCmds=py D:/UE5Projects/RTS_Survival/Source/Tools/FieldKits/setup_field_kit_rifle_grenade_gunner.py <steps>"
Steps (default: gunner sandbags sockets mounts effect):
  gunner    Ger_EIT_RifleGrenadeGunner: the Jager-Trupp rifleman (Ger_Inf_Kar's mesh and materials) with the sniper
            gunner's turret anim and grip, holding SM_Ger_InfWeapon_Kar_Schiessbecher; RifleGrenadeGunner_30MM fired
            from BulletLaunch0 in a steep lob, grenade bursts (NS_Explosion_Medium_1, Cue_Grenade_small)
  sockets   KitRifleGrenadeGunner (the gunner's feet) on the four hull meshes (SOCKETS below)
  mounts    RifleGrenadeGunnerMount on the four base Blueprints (variants inherit), hull mesh only
  sandbags  SM_RifleGrenadeGunner_Sandbags: imports the knee-high burlap sandbag ring built in Blender
            (sandbags/), with its textures and material, and sets it as the gunner's HostSandbagsMesh (placed at KitRifleGrenadeGunnerSandbags, on the StuG and Panzerjager I hulls only)
  effect    TEBP_Ger_FieldKitRifleGrenadeGunner (UTE_EmbeddedGunnerKit): Technology + TanksToApplyTo
  shared    icon, research (Sniper Loft, first free slot of RESEARCH_SLOTS), buttons, techmap. Hold
            Saved/AgentLocks/fieldkit_shared_assets.lockdir while it runs.
Grep FIELDKIT_SETUP / RGG_KIT in the log.
"""
from pathlib import Path
import sys
import traceback

import unreal as u

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import setup_field_kit_roof_grenade as kit  # noqa: E402

VEH = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/"
STUG = VEH + "Ger_Medium/Stug/Ger_Vehicle_StugIII"
MARDER = VEH + "Ger_Light/Marder1/Ger_Vehicle_Marder"
JAGER = VEH + "Ger_Light/PanzerJager1/Ger_Vehicle_PanzerJager1"
JAGER_LASER = VEH + "Ger_Light/PanzerJager1/Ger_Vehicle_PanzerJager_Laser"
WESPE = VEH + "Ger_Light/Wespe/Ger_Vehicle_Wespe"
SNIPER_GUNNER = kit.GERMAN + "/Ger_EIT_Sniper_Kar98"
RIFLEMAN = "/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/JagerTrupp/Ger_Inf_Kar"
RIFLE_MESH = "/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/German/Kar98/Mesh/SM_Ger_InfWeapon_Kar_Schiessbecher"
MUZZLE_SOCKET = "BulletLaunch0"
EXPLOSION = "/Game/RTS_Survival/SpecialEffects/AllExplosions/Niagara/Medium/NS_Explosion_Medium_1"
EXPLOSION_SOUND = "/Game/RTS_Survival/Sounds/Explosions/Grenades/SmallGrenade/Cue_Grenade_small"
LAUNCH_SOUND = "/Game/RTS_Survival/Sounds/WeaponSounds/Artillery/Mortars/MortarGrenadeWp/Cue_MortarGrenadeWeapon_Launch"
# Steep lob: apex = distance * 0.36 + 150 cm leaves at about 55 degrees at 20 m (the volley's angle) and steeper close
# in, so a grenade drops over a wall onto infantry behind it. The gunner holds his rifle at that angle while engaging.
# bRaiseArcOverObstacles: the lob is raised over walls between him and his target (AProjectile::RaiseArcOverObstacles).
ARCH = {"ApexHeightMultiplier": 0.36, "ApexHeightOffset": 150.0, "MinApexOffset": 150.0, "bRaiseArcOverObstacles": True}
AIM_PITCH = 55.0
MAX_PITCH = 60.0
# Never lob onto his own vehicle's surroundings.
MINIMUM_TARGET_RANGE = 300.0
# The gunner's feet (mesh space of each hull mesh; variants swap in their own hulls at runtime, the test's MESH lines
# list them). Heights from the hull vertices (Saved/FieldKits/RifleGrenadeGunner/hosts.json,
# dump_rifle_grenade_gunner_hosts.py): StuG engine deck behind the casemate (z 162); Marder fighting compartment, the
# free rear-right corner at the crew's standing height (z 134; the crew stand at the front-left, centre-right and
# rear-centre); Panzerjager I engine deck behind the gun shield (z 138); Wespe compartment floor (z 133) between the
# loaders, behind the gun. The Panzerjager hulls are drawn at X scale 1.15: the socket undoes it for the soldier.
JAGER_SCALE = (1 / 1.15, 1.0, 1.0)
# Owner 2026-12-16: on the StuG and Panzerjager I he stood too far back and floated, so he moved forward, stands
# SANDBAG_SINK cm into the deck and a ring of sandbags (SANDBAG_SOCKETS, same x/y) hides his shins and the deck seam.
SANDBAG_SINK = 35.0
STUG_FEET = (-232.0, 0.0, 166.0 - SANDBAG_SINK)
JAGER_FEET = (-110.0, 0.0, 122.0 - SANDBAG_SINK)
SOCKETS = [
    # (hull static mesh name, feet location, socket scale)
    ("SM_StugIII_BaseMesh", STUG_FEET, None),
    ("SM_Marder_Hull", (-205.0, 55.0, 134.0), None),
    ("SM_PanzerJager_Hull", JAGER_FEET, JAGER_SCALE),
    ("SM_PanzerJager_AmbushShield_Hull", JAGER_FEET, JAGER_SCALE),
    ("SM_PanzerJager_MobileBattery_Hull", JAGER_FEET, JAGER_SCALE),
    ("SM_PanzerJager_LaserAmmo_SDFence_Hull_AddOnPanels", JAGER_FEET, JAGER_SCALE),
    ("SM_Wespe_Hull", (-160.0, 0.0, 133.0), None),
    ("SM_Wespe_CamouflagedNest_Hull", (-160.0, 0.0, 133.0), None),
]
# The ring's base: a few cm under the deck so it never floats where the deck slopes.
SANDBAG_SOCKET_NAME = "KitRifleGrenadeGunnerSandbags"
SANDBAG_BASE_SINK = 6.0
SANDBAG_SOCKETS = [(name, (feet[0], feet[1], feet[2] + SANDBAG_SINK - SANDBAG_BASE_SINK), scale)
                   for name, feet, scale in SOCKETS if feet in (STUG_FEET, JAGER_FEET)]
SANDBAGS = kit.GERMAN + "/Meshes/SM_RifleGrenadeGunner_Sandbags"
# Built outside Unreal (owner 2026-12-16: browner, more detailed bags): sandbags/make_burlap_textures.py, then
# sandbags/build_sandbag_ring.py in Blender, write these; the sandbags step imports them.
SANDBAG_SOURCE = "D:/UE5Projects/RTS_Survival/Saved/FieldKits/RifleGrenadeGunner/Sandbags"
SANDBAG_COLOUR = kit.GERMAN + "/Meshes/T_RifleGrenadeGunner_Sandbags_D"
SANDBAG_NORMAL = kit.GERMAN + "/Meshes/T_RifleGrenadeGunner_Sandbags_N"
SANDBAG_MATERIAL = kit.GERMAN + "/Meshes/M_RifleGrenadeGunner_Sandbags"
# The opened hatch in the ring's middle: painted steel, coloured by the mesh's vertex colours.
HATCH_MATERIAL = kit.GERMAN + "/Meshes/M_RifleGrenadeGunner_Hatch"
SNIPER_LOFT = ("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Barracks/SniperLoft/"
               "Ger_Bxp_BarracksSniperLoft")
RESEARCH_SLOTS = (11, 9, 8, 7, 6, 5, 12)

kit.KIT_TECH = "Tech_FieldKit_RifleGrenadeGunner"
kit.GUNNER = kit.GERMAN + "/Ger_EIT_RifleGrenadeGunner"
# Variants inherit: Marder DualBarrel, the Panzerjager I AmbushShield and MobileBattery, the Wespe CamouflagedNest and
# RadixiteHowitzer. The Laser Panzerjager is its own Blueprint.
kit.KIT_HOSTS = [STUG, MARDER, JAGER, JAGER_LASER, WESPE]
kit.KIT_MOUNT_NAME = "RifleGrenadeGunnerMount"
kit.SOCKET_NAME = "KitRifleGrenadeGunner"
kit.TURRETS_WITHOUT_MOUNT = {}
kit.TANK_SUBTYPES = ["Tank_Stug", "Tank_Marder", "Tank_PzJager", "Tank_PzJagerLaser", "Tank_Wespe"]
kit.EFFECT_NAME = "TEBP_Ger_FieldKitRifleGrenadeGunner"
kit.RESEARCH_TITLE = "<Text_Title>Field Kit: Rifle-Grenade Gunner</>"
kit.RESEARCH_TEXT = ("A Jager-Trupp rifleman with a Schiessbecher cup launcher rides on every StuG III, Marder, "
                     "Panzerjager I and Wespe, variants included. He lobs rifle grenades in a steep arc at enemy "
                     "infantry up to 20 m away, over walls and cover; he never fires at vehicles, buildings or "
                     "aircraft. \\n<Text_sExp>Field kit:</> fitted to vehicles already built and to every new one, for "
                     "this mission only")
kit.RESEARCH_COMPONENT = "RifleGrenadeGunnerKitResearch"
kit.ICON = kit.ICON.replace("RoofGrenadeLauncher", "RifleGrenadeGunner")
kit.PLACEHOLDER_ICON = kit.ICON.replace("RifleGrenadeGunner", "RifleGrenade")
GERMAN_FACTIONS = ("GER_BREAKTHROUGH_DOCTRINE", "GER_STRIKE_DIVISION", "GER_ITALIAN_FACTION")


def log(message):
    u.log("RGG_KIT " + message)


def find_rifleman_mesh():
    """The Jager-Trupp rifleman's character mesh: the CDO's native Mesh holds the Blueprint's mesh and materials."""
    blueprint = u.load_asset(RIFLEMAN)
    if blueprint is None:
        raise RuntimeError(f"{RIFLEMAN} missing")
    cdo = u.get_default_object(u.BlueprintEditorLibrary.generated_class(blueprint))
    mesh = cdo.get_editor_property("mesh")
    if mesh is not None and mesh.get_skeletal_mesh_asset() is not None:
        log(f"rifleman mesh {mesh.get_skeletal_mesh_asset().get_name()}")
        return mesh
    raise RuntimeError(f"{RIFLEMAN} has no character mesh")


def make_weapon_setup():
    weapon, impact_count = kit.make_weapon_setup()
    weapon.set_editor_property("WeaponName", "RifleGrenadeGunner_30MM")
    weapon.set_editor_property("FireSocketName", MUZZLE_SOCKET)
    vfx = weapon.get_editor_property("WeaponVFX")
    explosion = u.load_asset(EXPLOSION)
    sound = u.load_asset(EXPLOSION_SOUND)
    launch = u.load_asset(LAUNCH_SOUND)
    if not (explosion and sound and launch):
        kit.fail(f"rifle grenade effects missing explosion={explosion} sound={sound} launch={launch}")
    # The roof launcher's surfaces show flame impacts; the Sprenggranate only bursts.
    impacts = vfx.get_editor_property("SurfaceImpactEffects")
    for surface in list(impacts.keys()):
        data = u.RTSSurfaceImpactData()
        data.set_editor_property("ImpactEffect", explosion)
        data.set_editor_property("ImpactSound", sound)
        impacts[surface] = data
    vfx.set_editor_property("SurfaceImpactEffects", impacts)
    vfx.set_editor_property("LaunchSound", launch)
    weapon.set_editor_property("WeaponVFX", vfx)
    arch = weapon.get_editor_property("ArchSettings")
    for name, value in ARCH.items():
        arch.set_editor_property(name, value)
    weapon.set_editor_property("ArchSettings", arch)
    return weapon, impact_count


def step_gunner():
    blueprint = kit.create_blueprint(kit.GUNNER, u.EmbeddedGrenadeLauncherTurret)
    u.BlueprintEditorLibrary.compile_blueprint(blueprint)
    cdo = u.get_default_object(u.BlueprintEditorLibrary.generated_class(blueprint))
    sniper = u.get_default_object(kit.generated_class(SNIPER_GUNNER))
    sniper_soldier = sniper.get_editor_property("SoldierMesh")
    rifleman = find_rifleman_mesh()
    soldier = cdo.get_editor_property("SoldierMesh")
    soldier.set_skeletal_mesh_asset(rifleman.get_skeletal_mesh_asset())
    soldier.set_editor_property("override_materials", rifleman.get_editor_property("override_materials"))
    kit.copy_properties(sniper_soldier, soldier, ["anim_class", "relative_location", "relative_rotation",
                                                  "relative_scale3d"])
    weapon_mesh = cdo.get_editor_property("WeaponMesh")
    sniper_weapon = sniper.get_editor_property("WeaponMesh")
    rifle = u.load_asset(RIFLE_MESH)
    if rifle is None or rifle.find_socket(MUZZLE_SOCKET) is None:
        kit.fail(f"{RIFLE_MESH} missing or without {MUZZLE_SOCKET}")
        return
    weapon_mesh.set_static_mesh(rifle)
    # Same Kar98k body as the sniper's rifle: same grip.
    kit.copy_properties(sniper_weapon, weapon_mesh, ["relative_location", "relative_rotation", "relative_scale3d"])
    settings = sniper.get_editor_property("InfantryTurretSettings")
    settings.set_editor_property("bEngageInfantryOnly", True)
    settings.set_editor_property("bIgnoreHostAttackOrders", True)
    settings.set_editor_property("bLimitTraverseArc", False)
    settings.set_editor_property("MaxPitch", MAX_PITCH)
    settings.set_editor_property("MinimumTargetRange", MINIMUM_TARGET_RANGE)
    cdo.set_editor_property("InfantryTurretSettings", settings)
    weapon, impact_count = make_weapon_setup()
    cdo.set_editor_property("GrenadeWeapon", weapon)
    cdo.set_editor_property("HighAngleAimPitch", AIM_PITCH)
    # Phase 2: the host gets the hand-aimed Rifle-grenade volley card (URifleGrenadeVolleyAimAbilityComponent).
    cdo.set_editor_property("bGivesHostRifleGrenadeVolley", True)
    u.EditorAssetLibrary.save_loaded_asset(blueprint, only_if_is_dirty=False)
    log(f"gunner soldier {soldier.get_skeletal_mesh_asset().get_name()} materials "
        f"{[m.get_name() if m else None for m in soldier.get_editor_property('override_materials')]} anim "
        f"{soldier.get_editor_property('anim_class')} weapon {weapon_mesh.static_mesh.get_name()} "
        f"grip {weapon_mesh.get_editor_property('relative_location')} impacts {impact_count}")
    kit.save(kit.GUNNER, "Ger_EIT_RifleGrenadeGunner")


def step_sockets():
    for socket_name, sockets in ((kit.SOCKET_NAME, SOCKETS), (SANDBAG_SOCKET_NAME, SANDBAG_SOCKETS)):
        set_sockets(socket_name, sockets)


def set_sockets(socket_name, sockets):
    for name, location, scale in sockets:
        path = kit.find_asset(name)
        mesh = u.load_asset(path)
        if mesh is None:
            kit.fail(f"socket mesh {name} not found")
            continue
        socket = mesh.find_socket(socket_name)
        if socket is None:
            socket = u.StaticMeshSocket(mesh)
            socket.set_editor_property("socket_name", socket_name)
            mesh.add_socket(socket)
            socket = mesh.find_socket(socket_name)
        socket.set_editor_property("relative_location", u.Vector(*location))
        socket.set_editor_property("relative_rotation", u.Rotator(0, 0, 0))
        socket.set_editor_property("relative_scale", u.Vector(*(scale or (1.0, 1.0, 1.0))))
        mesh.modify()
        log(f"socket {socket_name} {location} scale {scale} on {path}")
        kit.save(path, mesh.get_name())


def import_asset(source, destination, options=None):
    task = u.AssetImportTask()
    task.filename = source
    task.destination_path = destination.rsplit("/", 1)[0]
    task.destination_name = destination.rsplit("/", 1)[1]
    task.automated = True
    task.replace_existing = True
    task.save = False
    if options is not None:
        task.options = options
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    return u.load_asset(destination)


def fresh_material(path):
    """The material at path with its graph emptied, created if missing. Rebuilt in place, never deleted: deleting a
    package another editor has open leaves this headless editor stuck on a hidden overwrite prompt."""
    material = u.load_asset(path) if u.EditorAssetLibrary.does_asset_exist(path) else None
    if material is None:
        folder, name = path.rsplit("/", 1)
        return u.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, u.Material, u.MaterialFactoryNew())
    u.MaterialEditingLibrary.delete_all_material_expressions(material)
    return material


def make_sandbag_material(colour, normal):
    material = fresh_material(SANDBAG_MATERIAL)
    lib = u.MaterialEditingLibrary
    colour_node = lib.create_material_expression(material, u.MaterialExpressionTextureSample, -400, -100)
    colour_node.texture = colour
    lib.connect_material_property(colour_node, "RGB", u.MaterialProperty.MP_BASE_COLOR)
    normal_node = lib.create_material_expression(material, u.MaterialExpressionTextureSample, -400, 200)
    normal_node.texture = normal
    normal_node.sampler_type = u.MaterialSamplerType.SAMPLERTYPE_NORMAL
    lib.connect_material_property(normal_node, "RGB", u.MaterialProperty.MP_NORMAL)
    roughness = lib.create_material_expression(material, u.MaterialExpressionConstant, -200, 80)
    roughness.r = 0.92
    lib.connect_material_property(roughness, "", u.MaterialProperty.MP_ROUGHNESS)
    lib.recompile_material(material)
    return material


def make_hatch_material():
    material = fresh_material(HATCH_MATERIAL)
    lib = u.MaterialEditingLibrary
    vertex_colour = lib.create_material_expression(material, u.MaterialExpressionVertexColor, -400, 0)
    lib.connect_material_property(vertex_colour, "", u.MaterialProperty.MP_BASE_COLOR)
    roughness = lib.create_material_expression(material, u.MaterialExpressionConstant, -300, 200)
    roughness.r = 0.62
    lib.connect_material_property(roughness, "", u.MaterialProperty.MP_ROUGHNESS)
    metallic = lib.create_material_expression(material, u.MaterialExpressionConstant, -300, 300)
    metallic.r = 0.15
    lib.connect_material_property(metallic, "", u.MaterialProperty.MP_METALLIC)
    lib.recompile_material(material)
    return material


def step_sandbags():
    """Imports the Blender ring (sandbags/build_sandbag_ring.py) and its burlap textures (make_burlap_textures.py)."""
    colour = import_asset(SANDBAG_SOURCE + "/T_RifleGrenadeGunner_Sandbags_D.png", SANDBAG_COLOUR)
    normal = import_asset(SANDBAG_SOURCE + "/T_RifleGrenadeGunner_Sandbags_N.png", SANDBAG_NORMAL)
    if colour is None or normal is None:
        kit.fail("sandbag textures did not import (run sandbags/make_burlap_textures.py first)")
        return
    normal.set_editor_property("compression_settings", u.TextureCompressionSettings.TC_NORMALMAP)
    normal.set_editor_property("srgb", False)
    material = make_sandbag_material(colour, normal)
    hatch_material = make_hatch_material()
    options = u.FbxImportUI()
    options.set_editor_property("import_mesh", True)
    options.set_editor_property("import_materials", False)
    options.set_editor_property("import_textures", False)
    options.set_editor_property("import_as_skeletal", False)
    mesh_options = options.static_mesh_import_data
    mesh_options.set_editor_property("combine_meshes", True)
    mesh_options.set_editor_property("generate_lightmap_u_vs", True)
    mesh_options.set_editor_property("auto_generate_collision", False)
    mesh_options.set_editor_property("vertex_color_import_option", u.VertexColorImportOption.REPLACE)
    # Reimported over the existing mesh (replace_existing), never deleted first; see fresh_material.
    mesh = import_asset(SANDBAG_SOURCE + "/SM_RifleGrenadeGunner_Sandbags.fbx", SANDBAGS, options)
    if mesh is None:
        kit.fail("sandbag ring did not import (run sandbags/build_sandbag_ring.py first)")
        return
    for slot_name, slot_material in (("M_RifleGrenadeGunner_Sandbags", material),
                                     ("M_RifleGrenadeGunner_Hatch", hatch_material)):
        index = mesh.get_material_index(slot_name)
        if index < 0:
            kit.fail(f"sandbag ring has no material slot {slot_name}: "
                     f"{[str(m.material_slot_name) for m in mesh.static_materials]}")
            return
        mesh.set_material(index, slot_material)
    # A small prop seen from RTS height: drop detail quickly.
    lod_options = u.EditorScriptingMeshReductionOptions()
    lod_options.set_editor_property("reduction_settings", [
        u.EditorScriptingMeshReductionSettings(1.0, 1.0), u.EditorScriptingMeshReductionSettings(0.45, 0.35),
        u.EditorScriptingMeshReductionSettings(0.2, 0.15)])
    u.get_editor_subsystem(u.StaticMeshEditorSubsystem).set_lods(mesh, lod_options)
    box = mesh.get_bounding_box()
    log(f"sandbags {SANDBAGS} tris {mesh.get_num_triangles(0)} lods {mesh.get_num_lods()} "
        f"size {box.max.x - box.min.x:.0f} x {box.max.y - box.min.y:.0f} x {box.max.z - box.min.z:.0f} "
        f"min z {box.min.z:.1f}")
    for path in (SANDBAG_COLOUR, SANDBAG_NORMAL, SANDBAG_MATERIAL, HATCH_MATERIAL, SANDBAGS):
        kit.save(path, path.rsplit("/", 1)[1])
    blueprint = u.load_asset(kit.GUNNER)
    cdo = u.get_default_object(u.BlueprintEditorLibrary.generated_class(blueprint))
    cdo.set_editor_property("HostSandbagsMesh", mesh)
    cdo.set_editor_property("HostSandbagsSocketName", SANDBAG_SOCKET_NAME)
    u.EditorAssetLibrary.save_loaded_asset(blueprint, only_if_is_dirty=False)
    kit.save(kit.GUNNER, "Ger_EIT_RifleGrenadeGunner")


def step_mounts():
    kit.step_mounts()
    # Hull mesh only: the open-topped hosts' guns are turret actors, the gunner stays on the hull when they traverse.
    for host in kit.KIT_HOSTS:
        blueprint = u.load_asset(host)
        mount = kit.find_own_component(blueprint, kit.KIT_MOUNT_NAME)
        if mount is None:
            kit.fail(f"{host} has no {kit.KIT_MOUNT_NAME}")
            continue
        mount.set_editor_property("MountMesh", u.EmbeddedTurretMountMesh.TANK_HULL_STATIC_MESH)
        u.BlueprintEditorLibrary.compile_blueprint(blueprint)
        kit.save(host, blueprint.get_name())


def used_slots(blueprint):
    slots = set()
    for name, template, _ in kit.gather(blueprint):
        if name.startswith(kit.RESEARCH_COMPONENT):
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
    return slots


def step_research():
    blueprint = u.load_asset(SNIPER_LOFT)
    taken = used_slots(blueprint)
    free = [slot for slot in RESEARCH_SLOTS if slot not in taken]
    if not free:
        kit.fail(f"sniper loft has no free slot among {RESEARCH_SLOTS} (taken {sorted(taken)})")
        return
    template = kit.add_component(blueprint, u.ResearchTechnologyAbilityComp, kit.RESEARCH_COMPONENT)
    if template is None:
        return
    unit_cost = u.UnitCost()
    unit_cost.import_text("(ResourceCosts=(" + ",".join(f"({name}, {amount})" for name, amount in
                                                         kit.RESEARCH_COSTS.items()) + "))")
    settings_map = template.get_editor_property("TechAbilitySettingsPerFaction")
    for faction in GERMAN_FACTIONS:
        data = u.new_object(u.ResearchTechnologyAbilityTechnologyData, outer=template)
        data.set_editor_property("technology", kit.enum_value(u.Technology, kit.KIT_TECH))
        data.set_editor_property("costs", unit_cost)
        settings = u.ResearchTechnologyAbilitySettings()
        settings.set_editor_property("PreferredAbilityIndex", free[0])
        settings.set_editor_property("TechnologyData", data)
        settings_map[getattr(u.RTSFaction, faction)] = settings
    template.set_editor_property("TechAbilitySettingsPerFaction", settings_map)
    u.BlueprintEditorLibrary.compile_blueprint(blueprint)
    log(f"sniper loft research slot {free[0]} (taken {sorted(taken)}) factions {GERMAN_FACTIONS}")
    kit.save(SNIPER_LOFT, "Ger_Bxp_BarracksSniperLoft")


# ------------------------------------------------------------------------------------------------ volley card

VOLLEY_CARD_KEY = "7"  # EAimAbilityType::RifleGrenadeVolley
SQUAD_VOLLEY_CARD_KEY = "15"  # EGrenadeAbilityType::RifleGrenadeVolley: its icons are reused
VOLLEY_CARDS = {
    "IdAimAbility": ("IdThrowGrenade", "Rifle-Grenade Volley",
                     "The rifleman on the deck lobs <Text_sExp>3 Schiessbecher grenades</> at the targeted spot, "
                     "over walls. Aimed at an enemy vehicle he fires <Text_sExp>shaped charges</> that stick to it; "
                     "elsewhere the grenades burst among infantry."),
    "IdCancelAimAbility": ("IdCancelThrowGrenade", "Cancel Rifle-Grenade Volley",
                           "Stops the move to the firing position."),
}


def loc_text(key, text):
    return 'NSLOCTEXT("RifleGrenadeGunnerKit", "%s", "%s")' % (key, text.replace('"', "'"))


def step_card():
    table = u.load_asset(kit.BUTTONS)
    rows = kit.json.loads(u.DataTableFunctionLibrary.export_data_table_to_json_string(table))
    by_name = {row["Name"]: row for row in rows}
    for row_name, (icon_row, title, text) in VOLLEY_CARDS.items():
        squad_entry = by_name[icon_row]["CustomTypeMapping"].get(SQUAD_VOLLEY_CARD_KEY)
        log(f"{icon_row} key {SQUAD_VOLLEY_CARD_KEY} exported as {str(squad_entry)[:400]}")
        if isinstance(squad_entry, dict):
            entry = dict(squad_entry)
            entry["CustomTitle"] = "<Text_Title>" + title + "</>"
            entry["CustomDescription"] = text
        elif isinstance(squad_entry, str) and "CustomIcon=" in squad_entry:
            icon = squad_entry[squad_entry.index("CustomIcon="):].rstrip(")")
            entry = (f"(CustomTitle={loc_text(row_name + 'Title', '<Text_Title>' + title + '</>')},"
                     f"CustomDescription={loc_text(row_name + 'Description', text)},{icon})")
        else:
            kit.fail(f"{icon_row} has no key {SQUAD_VOLLEY_CARD_KEY} icon to reuse")
            return
        by_name[row_name]["CustomTypeMapping"][VOLLEY_CARD_KEY] = entry
        log(f"{row_name} key {VOLLEY_CARD_KEY} = {str(entry)[:400]}")
    if not u.DataTableFunctionLibrary.fill_data_table_from_json_string(table, kit.json.dumps(rows)):
        kit.fail("Buttons_DataTableb import")
        return
    check = kit.json.loads(u.DataTableFunctionLibrary.export_data_table_to_json_string(table))
    if len(check) != len(rows) or any(VOLLEY_CARD_KEY not in next(r for r in check if r["Name"] == name)[
            "CustomTypeMapping"] for name in VOLLEY_CARDS):
        kit.fail("Buttons_DataTableb readback")
        return
    kit.save(kit.BUTTONS, "Buttons_DataTableb")


STEPS = {"gunner": step_gunner, "sandbags": step_sandbags, "sockets": step_sockets, "mounts": step_mounts, "effect": kit.step_effect,
         "icon": kit.step_icon, "research": step_research, "buttons": kit.step_buttons, "techmap": kit.step_techmap, "card": step_card}
SHARED = ["icon", "research", "buttons", "techmap", "card"]


def main(arguments):
    arguments = [a for a in arguments if not a.startswith("-")]
    selected = arguments or ["gunner", "sandbags", "sockets", "mounts", "effect"]
    if selected == ["shared"]:
        selected = SHARED
    for step in selected:
        log(f"step {step}")
        try:
            STEPS[step]()
        except Exception:  # noqa: BLE001 - one failing step must not hide the others
            kit.fail(f"step {step} raised {traceback.format_exc()}")
        if kit.FAILURES and step in SHARED:
            break
    log("RESULT " + ("PASS" if not kit.FAILURES else "FAIL " + " | ".join(f[:300] for f in kit.FAILURES)))


if __name__ == "__main__":
    try:
        main(sys.argv[1:])
    finally:
        u.SystemLibrary.quit_editor()
